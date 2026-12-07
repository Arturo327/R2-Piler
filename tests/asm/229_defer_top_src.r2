extern fn exit (code : i32) : void;

fn stop () : void { exit(7); }

defer stop();

pub fn main () : i64 {
    return 0;
}
