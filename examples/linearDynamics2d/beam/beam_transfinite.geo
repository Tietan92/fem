SetFactory("OpenCASCADE");

//+
Rectangle(1) = {0, 0, 0, 1, 0.1, 0};

// --- Transfinite mesh settings ---
// The rectangle has 4 curves:
//   Curve 1: bottom  (length 1.0, along X)
//   Curve 2: right   (length 0.1, along Y)
//   Curve 3: top     (length 1.0, along X)
//   Curve 4: left    (length 0.1, along Y)
//
// Number of nodes on each pair of opposite edges must match.
// Adjust Nx / Ny to control mesh density.

Nx = 50;  // nodes along the long edges  (curves 1 and 3)
Ny = 6;   // nodes along the short edges (curves 2 and 4)

Transfinite Curve {1, 3} = Nx Using Progression 1;
Transfinite Curve {2, 4} = Ny Using Progression 1;

Transfinite Surface {1};   // fill the rectangle with a structured quad grid
Recombine Surface {1};     // merge triangles into quads

//+
Physical Surface("inner", 5) = {1};
//+
Physical Curve("border_left", 6) = {4};
//+
Physical Curve("border_right", 7) = {2};
//+
Physical Curve("border_up", 8) = {3};
//+
Physical Curve("border_down", 9) = {1};
