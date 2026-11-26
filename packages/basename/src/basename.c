int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        util_write_text(2, "usage: basename path [suffix]\n");
        return 2;
    }
    const char *path = argv[1];
    int length = (int)strlen(path);
    while (length > 1 && path[length - 1] == '/') --length;
    int start = length;
    while (start > 0 && path[start - 1] != '/') --start;
    int end = length;
    if (argc == 3) {
        int suffix_length = (int)strlen(argv[2]);
        if (suffix_length <= end - start) {
            int equal = 1;
            for (int i = 0; i < suffix_length; ++i) if (path[end - suffix_length + i] != argv[2][i]) equal = 0;
            if (equal) end -= suffix_length;
        }
    }
    if (end == start) util_write_text(1, "\n");
    else {
        util_write_all(1, path + start, (size_t)(end - start));
        util_write_text(1, "\n");
    }
    return 0;
}
