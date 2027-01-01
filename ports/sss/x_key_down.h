/*
 *  x_key_down.h - X11: is a key down, whoever has the keyboard? ShapeShiftShaver's (BasiliskII/src/SDL/video_sdl2.cpp, r94), as it is but
 *  for its first line, C here. ShapeShiftShaver is its home: corrections go there.
 *
 *  ShapeShiftShaver (C) 2026 Alexandre Lollini (alollini) and contributors. GNU GPL, version 2 or later.
 */
static bool x_key_down(unsigned long keysym)	// X11: is this key down, whoever has the keyboard?
{
	void *lib = dlopen("libX11.so.6", RTLD_LAZY);	// without its headers, as boot_keys_poll
	if (!lib)
		return false;
	void *(*xopen)(const char *) = (void *(*)(const char *))dlsym(lib, "XOpenDisplay");
	unsigned char (*code)(void *, unsigned long) = (unsigned char (*)(void *, unsigned long))dlsym(lib, "XKeysymToKeycode");
	int (*query)(void *, char *) = (int (*)(void *, char *))dlsym(lib, "XQueryKeymap");
	int (*xclose)(void *) = (int (*)(void *))dlsym(lib, "XCloseDisplay");
	void *d = xopen && code && query && xclose ? xopen(NULL) : NULL;
	char keys[32];
	memset(keys, 0, sizeof(keys));
	unsigned char k = 0;
	if (d) {
		k = code(d, keysym);
		query(d, keys);
		xclose(d);
	}
	dlclose(lib);
	return k && (keys[k >> 3] >> (k & 7) & 1);
}
