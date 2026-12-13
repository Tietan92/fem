SetFactory("OpenCASCADE");
Merge "Airplane.step";
//+
Physical Volume("airplane_volume", 159) = {1};
//+
Physical Surface("airplane_wing_upper_part", 160) = {53, 52, 54};
//+
Physical Surface("airplane_clamping", 161) = {59};
//+
Physical Surface("airplane_free_surface", 162) = {1, 2, 60, 12, 57, 5, 16, 13, 43, 42, 44, 35, 34, 36, 37, 6, 17, 47, 46, 32, 41, 21, 40, 50, 38, 39, 33, 48, 49, 31, 20, 63, 30, 51, 9, 3, 14, 7, 18, 10, 25, 11, 24, 22, 26, 23, 4, 8, 61, 15, 19, 62, 56, 29, 28, 27, 55, 58, 45};
