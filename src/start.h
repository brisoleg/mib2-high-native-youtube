/*
 * For programs without QNX's crt1.o: what it does before main. getenv and printf do not work without it.
 * sp: the stack as the program finds it
 */
#ifndef MIBTUBE_START_H
#define MIBTUBE_START_H
extern void _init_libc(int argc, char **argv, char **env, void *aux, void (*at_exit)(void));
static inline void start_libc(unsigned *sp)
{
    char **argv = (char **)(sp + 1), **env = argv + sp[0] + 1, **end = env;
    while (*end) end++;
    _init_libc((int)sp[0], argv, env, end + 1, 0);
}
#endif
