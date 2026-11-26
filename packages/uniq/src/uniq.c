static int output_record(const char *line, int count, int show_count, int duplicates_only, int unique_only) {
    if (duplicates_only && count < 2) return 0;
    if (unique_only && count != 1) return 0;
    if (show_count) {
        util_write_text(1, "    ");
        util_write_number(1, count);
        util_write_text(1, " ");
    }
    int length = (int)strlen(line);
    util_write_all(1, line, (size_t)length);
    if (!length || line[length - 1] != '\n') util_write_text(1, "\n");
    return 0;
}
int main(int argc, char **argv) {
    int show_count = 0;
    int duplicates_only = 0;
    int unique_only = 0;
    int index = 1;
    while (index < argc && argv[index][0] == '-') {
        if (!strcmp(argv[index], "-c")) show_count = 1;
        else if (!strcmp(argv[index], "-d")) duplicates_only = 1;
        else if (!strcmp(argv[index], "-u")) unique_only = 1;
        else {
            util_write_text(2, "uniq: unsupported option\n");
            return 2;
        }
        ++index;
    }
    if (argc - index > 1) {
        util_write_text(2, "usage: uniq [-cdu] [file]\n");
        return 2;
    }
    int descriptor = 0;
    int close_descriptor = 0;
    if (index < argc) {
        descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "uniq: cannot open file\n");
            return 1;
        }
        close_descriptor = 1;
    }
    char current[1024];
    char next[1024];
    int length = util_read_line(descriptor, current, 1024);
    if (length < 0) {
        if (close_descriptor) close(descriptor);
        return 1;
    }
    int count = 0;
    int status = 0;
    while (length > 0) {
        ++count;
        length = util_read_line(descriptor, next, 1024);
        if (length < 0) {
            status = 1;
            break;
        }
        if (length > 0 && !strcmp(current, next)) continue;
        output_record(current, count, show_count, duplicates_only, unique_only);
        if (length > 0) strcpy(current, next);
        count = 0;
    }
    if (count) output_record(current, count, show_count, duplicates_only, unique_only);
    if (close_descriptor) close(descriptor);
    return status;
}
