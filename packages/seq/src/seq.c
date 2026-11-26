int main(int argc, char **argv) {
    int first;
    int last;
    int step;
    if (argc == 2) {
        first = 1;
        last = util_parse_number(argv[1]);
        step = 1;
    } else if (argc == 3) {
        first = util_parse_number(argv[1]);
        last = util_parse_number(argv[2]);
        step = first <= last ? 1 : -1;
    } else if (argc == 4) {
        first = util_parse_number(argv[1]);
        step = util_parse_number(argv[2]);
        last = util_parse_number(argv[3]);
    } else {
        util_write_text(2, "usage: seq [first [step]] last\n");
        return 2;
    }
    if (!step) {
        util_write_text(2, "seq: step cannot be zero\n");
        return 2;
    }
    if ((step > 0 && first > last) || (step < 0 && first < last)) return 0;
    int value = first;
    for (;;) {
        util_write_number(1, value);
        util_write_text(1, "\n");
        if (value == last) break;
        if ((step > 0 && value > last - step) || (step < 0 && value < last - step)) break;
        value += step;
    }
    return 0;
}
