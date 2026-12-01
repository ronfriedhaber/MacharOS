typedef struct {
	ReadOut (*read)(Ofd, int);
	WriteOut (*write)(Ofd, void*, int);
} FileImpl;
