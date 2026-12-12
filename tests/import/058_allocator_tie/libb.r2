module "libb";

from "stdlib" import malloc, free;

pub fn bmalloc (n : u64) : ptr void {
	return malloc(n);
}

pub fn bfree (p : ptr void) : void {
	free(p);
}

allocator bmalloc;
deallocator bfree;
