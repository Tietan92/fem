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
