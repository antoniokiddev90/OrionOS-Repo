static char sort_data[65536];
static int sort_count;
static char *sort_line(int index) {
    return sort_data + index * 512;
}
int main(int argc, char **argv) {
    int reverse = 0;
    int unique = 0;
    int index = 1;
    while (index < argc && argv[index][0] == '-') {
        if (!strcmp(argv[index], "-r")) reverse = 1;
        else if (!strcmp(argv[index], "-u")) unique = 1;
        else {
            util_write_text(2, "sort: unsupported option\n");
            return 2;
        }
        ++index;
    }
    if (argc - index > 1) {
        util_write_text(2, "usage: sort [-ru] [file]\n");
        return 2;
    }
    int descriptor = 0;
    int close_descriptor = 0;
    if (index < argc) {
        descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "sort: cannot open file\n");
            return 1;
        }
        close_descriptor = 1;
    }
    char line[512];
    int length;
    int status = 0;
    sort_count = 0;
    while ((length = util_read_line(descriptor, line, 512)) > 0) {
        if (sort_count >= 128) {
            util_write_text(2, "sort: input exceeds 128 lines\n");
            status = 1;
            break;
        }
        if (length >= 512) length = 511;
        memcpy(sort_line(sort_count), line, (size_t)length);
        sort_line(sort_count)[length] = 0;
        ++sort_count;
    }
    if (length < 0) status = 1;
    if (close_descriptor) close(descriptor);
    for (int i = 0; i < sort_count; ++i) {
        for (int j = i + 1; j < sort_count; ++j) {
            int order = strcmp(sort_line(i), sort_line(j));
            if ((reverse && order < 0) || (!reverse && order > 0)) {
                char temporary[512];
                strcpy(temporary, sort_line(i));
                strcpy(sort_line(i), sort_line(j));
                strcpy(sort_line(j), temporary);
            }
        }
    }
    for (int i = 0; i < sort_count; ++i) {
        if (unique && i && !strcmp(sort_line(i), sort_line(i - 1))) continue;
        int line_length = (int)strlen(sort_line(i));
        util_write_all(1, sort_line(i), (size_t)line_length);
        if (!line_length || sort_line(i)[line_length - 1] != '\n') util_write_text(1, "\n");
    }
    return status;
}
