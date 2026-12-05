module "fnum";

export fn scale (x : f64) : f64 { return x * 2.0; }

export fn half (x : f32) : f32 { return x / 2.0; }

export struct F { x : f64; y : f32; };

export var g : f64 = 3.25;
