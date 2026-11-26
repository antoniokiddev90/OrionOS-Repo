int main(int argc, char **argv) {
    int append = 0;
    int index = 1;
    if (index < argc && !strcmp(argv[index], "-a")) {
        append = 1;
        ++index;
    }
    int file_count = argc - index;
    if (file_count > 31) {
        util_write_text(2, "tee: too many output files\n");
        return 2;
    }
    int descriptors[31];
    for (int i = 0; i < file_count; ++i) {
        int flags = 1 | 64 | (append ? 1024 : 512);
        descriptors[i] = open(argv[index + i], flags, 0644);
        if (descriptors[i] < 0) {
            util_write_text(2, "tee: cannot open output file: ");
            util_write_text(2, argv[index + i]);
            util_write_text(2, "\n");
            return 1;
        }
    }
    char buffer[512];
    ssize_t count;
    int status = 0;
    while ((count = read(0, buffer, 512)) > 0) {
        if (util_write_all(1, buffer, (size_t)count) != 0) status = 1;
        for (int i = 0; i < file_count; ++i) if (util_write_all(descriptors[i], buffer, (size_t)count) != 0) status = 1;
    }
    if (count < 0) status = 1;
    for (int i = 0; i < file_count; ++i) close(descriptors[i]);
    return status;
}
