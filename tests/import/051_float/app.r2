module "app";
import "lib";

pub fn main() : i64
{
	return (lib::scale(1.5) as i64) + (lib::half(5.0) as i64) + (lib::g as i64);
}
