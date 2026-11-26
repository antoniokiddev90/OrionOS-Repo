int main(int argc, char **argv) {
    if (argc != 2) {
        util_write_text(2, "usage: dirname path\n");
        return 2;
    }
    char path[512];
    int length = (int)strlen(argv[1]);
    if (length >= 511) {
        util_write_text(2, "dirname: path is too long\n");
        return 1;
    }
    memcpy(path, argv[1], (size_t)length + 1);
    while (length > 1 && path[length - 1] == '/') path[--length] = 0;
    int slash = -1;
    for (int i = 0; i < length; ++i) if (path[i] == '/') slash = i;
    if (slash < 0) util_write_text(1, ".\n");
    else if (slash == 0) util_write_text(1, "/\n");
    else {
        path[slash] = 0;
        util_write_text(1, path);
        util_write_text(1, "\n");
    }
    return 0;
}
