// genver.cpp - writes a version.h for app.rc from the current local time.
// FileVersion string = YYYYMMDD_HHMMSS ; numeric = YYYY,MMDD,HHMM,SS
#include <cstdio>
#include <ctime>
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    time_t t = time(nullptr);
    tm l; localtime_s(&l, &t);
    FILE* f = nullptr;
    if (fopen_s(&f, argv[1], "w") || !f) return 1;
    fprintf(f, "#define VER_NUM %d,%d,%d,%d\n", l.tm_year + 1900, (l.tm_mon + 1) * 100 + l.tm_mday, l.tm_hour * 100 + l.tm_min, l.tm_sec);
    fprintf(f, "#define VER_STR \"%04d%02d%02d_%02d%02d%02d\"\n", l.tm_year + 1900, l.tm_mon + 1, l.tm_mday, l.tm_hour, l.tm_min, l.tm_sec);
    fclose(f);
    return 0;
}
