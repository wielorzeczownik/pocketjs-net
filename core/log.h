#ifndef LOG_H
#define LOG_H

void log_line(const char *format, ...) __attribute__((format(printf, 1, 2)));
void log_reset(void);

void log_set_path(const char *path);

#endif
