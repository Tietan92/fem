//+
SetFactory("OpenCASCADE");
Box(1) = {0, 0, 0, 1, 0.1, 0.1};

//+
Physical Surface("clamping", 13) = {1};
//+
Physical Surface("end", 14) = {2};
//+
Physical Surface("left", 15) = {3};
//+
Physical Surface("right", 16) = {4};
//+
Physical Surface("bottom", 17) = {5};
//+
Physical Surface("down", 18) = {6};
//+
Physical Volume("volume", 19) = {1};

// ============================================================
// Transfinite meshing
// ============================================================
// Line grouping (found via inspection of the OpenCASCADE box):
//   X-direction (length 1)   -> Lines {9, 10, 11, 12}
//   Y-direction (length 0.1) -> Lines {2, 4, 6, 8}
//   Z-direction (length 0.1) -> Lines {1, 3, 5, 7}
//
// Number of mesh nodes along each direction (edit as needed).
nx = 41; // nodes along the 1 m length (x)
ny = 6;  // nodes along the 0.1 m width (y)
nz = 6;  // nodes along the 0.1 m height (z)

Transfinite Curve {9, 10, 11, 12} = nx;
Transfinite Curve {2, 4, 6, 8}    = ny;
Transfinite Curve {1, 3, 5, 7}    = nz;

Transfinite Surface {1};
Transfinite Surface {2};
Transfinite Surface {3};
Transfinite Surface {4};
Transfinite Surface {5};
Transfinite Surface {6};

Transfinite Volume {1};

Recombine Surface {1, 2, 3, 4, 5, 6};

// Ensure a fully hexahedral mesh
Mesh.RecombineAll = 1;
Mesh.Algorithm3D  = 1
