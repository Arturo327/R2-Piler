var seen : i64 = 0;

fn add (n : i64) : void { seen = seen * 10 + n; }

fn early (flag : i64) : i64 {
    defer add(1);
    if (flag != 0) {
        defer add(2);
        return 0;
    }
    return 1;
}

pub fn main () : i64 {
    early(1);
    var i : i64 = 0;
    while (i < 3) {
        i++;
        defer add(3 + i);
        if (i == 1) continue;
        if (i == 3) break;
    }
    return seen - 21456;
}
