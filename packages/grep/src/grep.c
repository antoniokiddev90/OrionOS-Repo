static int contains_text(const char *line, const char *pattern, int insensitive) {
    size_t line_length = strlen(line);
    size_t pattern_length = strlen(pattern);
    if (!pattern_length) return 1;
    if (pattern_length > line_length) return 0;
    for (size_t i = 0; i + pattern_length <= line_length; ++i) {
        size_t j = 0;
        while (j < pattern_length) {
            int left = line[i + j];
            int right = pattern[j];
            if (insensitive) {
                left = util_lower(left);
                right = util_lower(right);
            }
            if (left != right) break;
            ++j;
        }
        if (j == pattern_length) return 1;
    }
    return 0;
}
static int grep_file(const char *path, int descriptor, const char *pattern, int insensitive, int invert, int number_lines, int count_only, int files_only, int show_name) {
    char line[1024];
    int line_number = 0;
    int matched = 0;
    int result = 0;
    int length;
    while ((length = util_read_line(descriptor, line, 1024)) > 0) {
        ++line_number;
        int found = contains_text(line, pattern, insensitive);
        if (invert) found = !found;
        if (!found) continue;
        ++matched;
        if (files_only) continue;
        if (count_only) continue;
        if (show_name) {
            util_write_text(1, path);
            util_write_text(1, ":");
        }
        if (number_lines) {
            util_write_number(1, line_number);
            util_write_text(1, ":");
        }
        util_write_all(1, line, (size_t)length);
        if (!length || line[length - 1] != '\n') util_write_text(1, "\n");
    }
    if (length < 0) result = 1;
    if (files_only && matched) {
        util_write_text(1, path);
        util_write_text(1, "\n");
    } else if (count_only) {
        if (show_name) {
            util_write_text(1, path);
            util_write_text(1, ":");
        }
        util_write_number(1, matched);
        util_write_text(1, "\n");
    }
    return result;
}
int main(int argc, char **argv) {
    int insensitive = 0;
    int invert = 0;
    int number_lines = 0;
    int count_only = 0;
    int files_only = 0;
    int index = 1;
    while (index < argc && argv[index][0] == '-') {
        if (!strcmp(argv[index], "--")) {
            ++index;
            break;
        }
        for (int option = 1; argv[index][option]; ++option) {
            if (argv[index][option] == 'i') insensitive = 1;
            else if (argv[index][option] == 'v') invert = 1;
            else if (argv[index][option] == 'n') number_lines = 1;
            else if (argv[index][option] == 'c') count_only = 1;
            else if (argv[index][option] == 'l') files_only = 1;
            else {
                util_write_text(2, "grep: unsupported option\n");
                return 2;
            }
        }
        ++index;
    }
    if (index >= argc) {
        util_write_text(2, "usage: grep [-ivncl] pattern [file ...]\n");
        return 2;
    }
    const char *pattern = argv[index++];
    int file_count = argc - index;
    if (!file_count) return grep_file("", 0, pattern, insensitive, invert, number_lines, count_only, files_only, 0);
    int status = 0;
    for (; index < argc; ++index) {
        int descriptor = open(argv[index], 0, 0);
        if (descriptor < 0) {
            util_write_text(2, "grep: cannot open file: ");
            util_write_text(2, argv[index]);
            util_write_text(2, "\n");
            status = 2;
            continue;
        }
        if (grep_file(argv[index], descriptor, pattern, insensitive, invert, number_lines, count_only, files_only, file_count > 1) != 0) status = 2;
        close(descriptor);
    }
    return status;
}
