typedef struct {
	int (*read)(Ofd, void*, int);
	int (*write)(Ofd, void*, int);
} FileImpl;

typedef struct {
	char* fpath;
} Ofd;



int strndcmp(char* x, char* y) {
	int i = 0;
	while (1) {
		char xi = x[i];
		char yi = y[i];

		//if (xi == 0 && yi != 0) { return -1; }
		//if (xi != 0 && yi == 0) { return -1; }
		
		if (xi != yi) {return -1;}

		i++
	}

	return ;
}

int read(Ofd* ofd, void* x, n) {
	if (strndcmp(ofd->fpath,"/sys/time") == 0) {		
	
	}
}
