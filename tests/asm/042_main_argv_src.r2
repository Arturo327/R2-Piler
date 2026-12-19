fn seed() : i64 { return 5; }
var g : i64 = seed();

pub fn main(argc : i64, argv : ptr ptr i8) : i64 {
    if (g != 5) { return 90; }
    if (argc != 4) { return 91; }
    if (argv[0] == NULL) { return 92; }
    if (@(argv[1]) != 'u') { return 93; }
    if (@(argv[2]) != 'd') { return 94; }
    if (@(argv[3]) != 't') { return 95; }
    if (argv[4] != NULL) { return 96; }
    return 0;
}
