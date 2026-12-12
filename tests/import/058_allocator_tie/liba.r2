module "liba";

from "stdlib" import malloc, free;

pub fn amalloc (n : u64) : ptr void {
	return malloc(n);
}

pub fn afree (p : ptr void) : void {
	free(p);
}

allocator amalloc;
deallocator afree;
