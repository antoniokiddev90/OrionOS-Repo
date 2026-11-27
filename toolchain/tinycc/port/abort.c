void abort(void) {
    __asm__ volatile("ud2");
    for (;;) {}
}
