#ifndef FT_LOG_H
#define FT_LOG_H

#ifndef BLACKFIN

#ifdef FREETRIBE_LOG_SYSEX

void eos_debug_log(const char *format, ...);

#define LOG(...)                eos_debug_log(__VA_ARGS__)
#define print_semihosting(...)  eos_debug_log(__VA_ARGS__)

#else

extern void (print_semihosting)(const char *format, ...);

// One argument is literal text; additional arguments enable formatting.
#define LOG(str, ...)                                      \
    (sizeof(#__VA_ARGS__) == 1                              \
        ? (print_semihosting)("%s", (str))                   \
        : (print_semihosting)((str), ##__VA_ARGS__))

/* Keep existing direct calls using the same argument handling as LOG. */
#define print_semihosting(...) LOG(__VA_ARGS__)

#endif /* FREETRIBE_LOG_SYSEX */

#ifdef DEBUG
  #define DLOG(...)             LOG(__VA_ARGS__)
#else
  #define DLOG(...)             ((void)0)
#endif

#endif /* BLACKFIN */

/// @TODO: DSP should also get a logging interface that just pipes thru to CPU

#endif
