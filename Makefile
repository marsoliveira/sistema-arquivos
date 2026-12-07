myfs: main.c disk.c inode.c vfs.c util.c myfs.c
	gcc -Wall -o myfs main.c disk.c inode.c vfs.c util.c myfs.c