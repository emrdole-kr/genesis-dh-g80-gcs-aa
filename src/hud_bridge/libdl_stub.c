void *dlsym(void *handle, const char *symbol) {
    (void)handle;
    (void)symbol;
    return 0;
}

void *dlopen(const char *filename, int flag) {
    (void)filename;
    (void)flag;
    return 0;
}
