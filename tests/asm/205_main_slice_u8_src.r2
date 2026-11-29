pub fn main(args : (ptr u8)[]) : i64 {
    if (args.len != 1) { return 90; }
    if (args[0] == NULL) { return 91; }
    if (@(args[0]) == 0) { return 92; }
    return 0;
}
