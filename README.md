# FEM Solver — Transient Heat Conduction & Structural Dynamics

![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![OpenMP](https://img.shields.io/badge/parallel-OpenMP-4B8BBE)
![Eigen](https://img.shields.io/badge/linear%20algebra-Eigen%203-6A1B9A)
![ViennaCL](https://img.shields.io/badge/iterative%20solver-ViennaCL-2E7D32)
![CMake](https://img.shields.io/badge/build-CMake%20%E2%89%A5%203.18-064F8C?logo=cmake)
![Status](https://img.shields.io/badge/status-work%20in%20progress-orange)

A finite element framework written from scratch in **modern C++20** for **transient linear heat conduction**
and **linear elastodynamics** in **2D and 3D**. It is built for speed: the global system is assembled in parallel
with OpenMP, and each time step is solved with a preconditioned Conjugate Gradient method.
A lightweight Python front end handles the problem setup and passes data to the native solvers
**through shared memory, without copying files**. A VTK renderer animates the results.

> Every part of the pipeline is my own work, from the strong form of the PDE through the weak form and
> isoparametric element formulation to the parallel assembly, the time integration and the visualization.
> The derivations are written up in [`docs/`](docs).

---

## Results

### Aircraft under vertical base excitation: 3D linear elastodynamics

An aluminium aircraft model with 21,091 nodes. The clamped fuselage section moves vertically: a slow 0.2 Hz sway
plus several higher-frequency components with random phases. The colors show the von Mises stress.
10 s simulated at 150 time steps per second, played back in real time.

https://github.com/user-attachments/assets/f520d4e0-f44e-4ef5-9818-14321b619f1e

### CPU cooler heating up: 3D transient heat conduction

A copper CPU cooler with 155,263 nodes, starting at 20 °C. Heat enters through the CPU contact surface, and all
other surfaces lose heat to the surrounding 20 °C air by convection. 400 s simulated, played back at 20× speed.

https://github.com/user-attachments/assets/7da51219-bbb4-4ef5-95a4-f9c531c2d53c

Both videos were rendered with `femplot` straight from the Python front end (`Postprocessor.writeToVideo`).

---

## Highlights

| | |
|---|---|
| **Physics** | Transient heat conduction (Dirichlet, Neumann, Robin/convective BCs) · Linear elastodynamics with full stress recovery and von Mises stress |
| **Dimensions** | 2D and 3D, mixed-element meshes |
| **Elements** | `Line2`, `Triangle3`, `Quadrangle4`, `Tetrahedron4`, `Hexahedron8` (isoparametric, Gauss quadrature) |
| **Time integration** | Implicit, unconditionally stable: 1st-order backward Euler (heat), 2nd-order backward difference for $\ddot{u}$ (dynamics) |
| **Linear solver** | Jacobi-preconditioned Conjugate Gradient (ViennaCL), warm-started from the previous time step |
| **Parallelism** | OpenMP element loops with thread-private triplet buffers: no locks in the hot loop |
| **Language** | C++20: `std::span`, `std::variant` + `std::visit`, `constexpr` lambdas, structured bindings, abbreviated function templates, `std::set::contains` |
| **Interop** | Zero-copy data exchange Python ⇄ C++ via Boost.Interprocess shared memory and pybind11 |
| **Visualization** | Native VTK renderer (`femplot`) with animated scalar fields, boundary group overlays and H.264 video export |

---

## Architecture

```mermaid
flowchart LR
    subgraph Python["Python front end"]
        A[Gmsh .msh mesh] --> B[Preprocessor<br/>material · BCs · ICs · Δt]
        F[Postprocessor]
    end

    subgraph SHM["Shared memory<br/>(Boost.Interprocess)"]
        S[(parameters<br/>BC time series<br/>initial conditions)]
    end

    subgraph CPP["C++20 core"]
        C[Mesh parser] --> D[Parallel assembly<br/>OpenMP + std::variant elements]
        D --> E[Time loop<br/>PCG solve per step]
        E --> O[Binary result file<br/>+ min/max statistics]
    end

    B -- pybind11 shm_module --> S
    S --> C
    O --> R[femplot<br/>VTK renderer]
    F --> R
```

```
.
├── cpp/
│   ├── core/          # element library + mesh / output / solver helpers (fem_core_2d, fem_core_3d)
│   │   └── include/
│   │       ├── elements2d/    Line2 · Triangle3 · Quadrangle4
│   │       └── elements3d/    Line2 · Triangle3 · Quadrangle4 · Tetrahedron4 · Hexahedron8
│   ├── solvers/       # solverLinearHeatConduction{2d,3d}, solverLinearDynamics{2d,3d}
│   ├── bindings/      # pybind11 module: shared-memory arrays for Python
│   └── renderer/      # femplot: VTK-based interactive / animated result viewer
├── python/            # Preprocessor / Postprocessor API
└── docs/              # theory: strong form → weak form → FE discretization
```

---

## Performance engineering

Speed is a design goal from the start. The current version focuses on **shared-memory parallelism** and on
avoiding work that is not needed.

### 1. Lock-free parallel assembly
Each OpenMP thread integrates its elements independently and collects the contributions in a **thread-private**
`std::vector<Eigen::Triplet>`. The threads merge their buffers only once, at the end of the parallel region,
by moving them in a single critical section. The `nowait` clauses let threads move from the Neumann boundary
loop to the volume loop without waiting at a barrier.

```cpp
#pragma omp parallel
{
    std::vector<Eigen::Triplet<double>> localK;            // thread-private, no contention
    std::array<supportedElements,5> elements = {Line2{}, Triangle3{}, Quadrangle4{},
                                                Tetrahedron4{}, Hexahedron8{}};
    #pragma omp for nowait
    for (int e = mesh.numOfBoundaryElements; e < mesh.numOfElements; ++e)
        std::visit([&](auto& elem) { /* integrate, scatter into localK */ },
                   elements[mesh.elements[e].type]);

    #pragma omp critical
    mergeVec(globalK, localK);                              // one move-merge per thread
}
K.setFromTriplets(globalK.begin(), globalK.end());
```

### 2. Static polymorphism instead of virtual dispatch
Element types live in a `std::variant` and are called through `std::visit`. The element kernels have no
vtable indirection and can be inlined. All element matrices have **fixed sizes** (e.g. `Eigen::Matrix<double,8,8>`
for the H8), so Eigen keeps them on the stack and can vectorize the operations.

### 3. Compile-time precomputation
For the hexahedron, the Gauss weights and the shape-function gradients at all 27 quadrature points are
computed **at compile time** with `constexpr` lambdas:

```cpp
static constexpr std::array<double,27> gaussWeights = []() constexpr {
    std::array<double,3> w1D{5.0/9.0, 8.0/9.0, 5.0/9.0};
    std::array<double,27> w{};
    for (int i = 0, n = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) w[n++] = w1D[i] * w1D[j] * w1D[k];
    return w;
}();
```

The quantities that depend on the geometry (Jacobian determinants and physical gradients) are computed once
in `setNodes()` and reused by every integral of the element.

### 4. Assemble once, solve many times
The system is linear, so all operators are assembled **once before the time loop**: the system matrix, the
time-integration RHS matrix, the boundary-allocation matrices and the stress-recovery matrix. Each time step
then needs only sparse matrix-vector products and one PCG solve:

* **Dirichlet DOFs are eliminated** from the system (reduced system), so the matrix stays SPD and CG can be used.
* **Warm start:** each solve starts from the previous time step's solution, which cuts the number of CG iterations.
* **Stress recovery** is one sparse matrix-vector product, $\boldsymbol{\sigma} = \boldsymbol{S}\,\boldsymbol{u}$, with a precomputed nodal-averaging operator.

### 5. Zero-copy I/O path
The input data never touches the disk. Python writes it into a named shared memory segment, and the solver maps it
straight into `std::span` and `Eigen::Map` views. Results are streamed to a compact **binary** file. The
min/max values of each field are tracked on the fly, so the renderer can set its color scales without
reading the file a second time.

---

## Physics & numerics

### Transient heat conduction
$$\rho\, c_p\, \dot T - \nabla\cdot(k\,\nabla T) = 0 \quad \text{in } \Omega$$

with Dirichlet ($T=\bar T$), Neumann ($-k\,\partial_n T = \bar q$) and Robin ($-k\,\partial_n T = \alpha\,(T-\bar T)$)
boundary conditions. Semi-discrete form and backward-Euler step:

$$\left(\tfrac{1}{\Delta t}\boldsymbol{M} + \boldsymbol{K} + \boldsymbol{R}\right)\boldsymbol{T}^{n+1} = \tfrac{1}{\Delta t}\boldsymbol{M}\,\boldsymbol{T}^{n} + \boldsymbol{f}^{n+1}$$

### Linear elastodynamics
$$\rho\,\ddot{\boldsymbol u} - \nabla\cdot\boldsymbol\sigma(\boldsymbol u) = \boldsymbol 0, \qquad
\boldsymbol\sigma = \lambda\,\mathrm{tr}(\boldsymbol\varepsilon)\,\boldsymbol I + 2\mu\,\boldsymbol\varepsilon$$

with an implicit second-order difference in time:

$$\left(\tfrac{1}{\Delta t^2}\boldsymbol{M} + \boldsymbol{K}\right)\boldsymbol{u}^{n+1} = \tfrac{1}{\Delta t^2}\boldsymbol{M}\left(2\boldsymbol{u}^{n} - \boldsymbol{u}^{n-1}\right) + \boldsymbol{f}^{n+1}$$

The output contains the displacements, all stress components (6 in 3D), and the **von Mises equivalent stress**.
The 2D solver uses the 3D Lamé constants (plane strain).

### Documentation
Full derivations are in [`docs/`](docs):

* **Heat conduction:** [strong form](docs/linear%20heat%20conduction/01%20strong%20formulation.md) → [weak form](docs/linear%20heat%20conduction/02%20weak%20form.md) → [FE formulation](docs/linear%20heat%20conduction/03%20finite%20element%20formulation.md)
* **Linear dynamics:** [strong form](docs/linear%20dynamics/01%20strong%20formulation.md) → [weak form](docs/linear%20dynamics/02%20weak%20form.md) → [FE formulation](docs/linear%20dynamics/03%20finite%20element%20formulation.md) → [stress recovery](docs/linear%20dynamics/04%20stress%20tensor%20calculation.md)
* **Elements 2D:** [general](docs/2D%20isoparametric%20elements/general.md) · [T3](docs/2D%20isoparametric%20elements/linear%20triangle%20element%20T3.md) · [Q4](docs/2D%20isoparametric%20elements/linear%20rectangular%20element%20Q4.md) · [T6](docs/2D%20isoparametric%20elements/quadratic%20triangle%20element%20(T6).md)
* **Elements 3D:** [general](docs/3D%20isoparametric%20elements/general.md) · [T4](docs/3D%20isoparametric%20elements/linear%20tetrahedral%20element%20T4.md) · [H8](docs/3D%20isoparametric%20elements/linear%20hexahedral%20Element%20H8.md)

---

## Build

### Requirements
| Dependency | Purpose |
|---|---|
| C++20 compiler (GCC ≥ 11 / Clang ≥ 14) | core language |
| CMake ≥ 3.18 | build system |
| OpenMP | shared-memory parallelism |
| [Eigen 3](https://eigen.tuxfamily.org) | dense/sparse linear algebra, assembly |
| [ViennaCL](https://viennacl.sourceforge.net) | preconditioned CG solver |
| Boost (Interprocess) | shared memory |
| pybind11 | Python bindings |
| VTK 9 | visualization (`femplot`) |
| Python 3 + NumPy | front end |

Eigen and ViennaCL are used header-only. Place them in `cpp/core/include/Eigen` and `cpp/core/include/viennacl`
(both paths are git-ignored).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

This builds the four solver executables, the `shm_module` Python extension and the `femplot` renderer.
All of them are placed in `bin/` at the repository root (git-ignored); the build directory only holds intermediate files.
The Python front end finds them there automatically, so a solver can be selected by name, e.g.
`setSolver("solverLinearHeatConduction2d")`. To use binaries from another location, set the `FEM_BIN_DIR` environment variable.
The solvers use **precompiled headers** (`pch.hpp`) to keep rebuilds fast.


## Author

**Stefan Heiland**: simulation engineering, numerical methods and high-performance C++.
This repository is a portfolio project and is under active development.
