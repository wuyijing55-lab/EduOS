/*
 * syscall_table.c - 系统调用表
 * 
 * 基于 Linux x86 系统调用表结构
 */

#include <syscall.h>
#include <types.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/poll.h>
#include <sys/mman.h>

/* 外部系统调用函数声明 */

/* 进程管理 */
extern int sys_exit(int status);
extern int sys_fork(void);
extern int sys_execve(const char *path, char *const argv[], char *const envp[]);
extern int sys_getpid(void);
extern int sys_getppid(void);
extern int sys_waitpid(pid_t pid, int *status, int options);

/* 信号管理（POSIX） */
extern int sys_kill(pid_t pid, int sig);
extern int sys_sigaction(int signum, const struct sigaction *act, struct sigaction *oldact);
extern int sys_sigprocmask(int how, const sigset_t *set, sigset_t *oldset);
extern int sys_pause(void);
extern void *sys_signal(int signum, void *handler);

/* 文件描述符操作（POSIX） */
extern int sys_dup(int oldfd);
extern int sys_dup2(int oldfd, int newfd);
extern int sys_pipe(int pipefd[2]);
extern int sys_fcntl(int fd, int cmd, unsigned long arg);

/* 文件状态（POSIX） */
extern int sys_stat(const char *path, struct stat *buf);
extern int sys_fstat(int fd, struct stat *buf);
extern int sys_lstat(const char *path, struct stat *buf);

/* 设备控制（POSIX） */
extern int sys_ioctl(int fd, unsigned long request, unsigned long arg);

/* 时间 */
extern int sys_time(uint32_t *tloc);
extern int sys_gettimeofday(struct timeval *tv, struct timezone *tz);
extern int sys_nanosleep(const struct timespec *req, struct timespec *rem);
extern int sys_select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds, struct timeval *timeout);
extern int sys_poll(struct pollfd *fds, unsigned int nfds, int timeout);

/* 文件I/O */
extern int sys_read(int fd, char *buf, size_t count);
extern int sys_write(int fd, const char *buf, size_t count);
extern int sys_open(const char *path, int flags, int mode);
extern int sys_close(int fd);
extern int sys_lseek(int fd, off_t offset, int whence);
extern int sys_creat(const char *path, mode_t mode);
extern int sys_unlink(const char *path);

/* 目录操作 */
extern int sys_mkdir(const char *path, mode_t mode);
extern int sys_rmdir(const char *path);
extern int sys_chdir(const char *path);

/* 内存管理 */
extern void *sys_brk(void *addr);
extern void *sys_mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset);
extern int sys_munmap(void *addr, size_t length);
extern int sys_ftruncate(int fd, off_t length);
extern int sys_shm_open(const char *name, int oflag, mode_t mode);
extern int sys_shm_unlink(const char *name);

/* 优先级和调度相关 */
extern int sys_nice(int increment);
extern int sys_getpriority(int which, int who);
extern int sys_setpriority(int which, int who, int prio);
extern int sys_sched_setscheduler(pid_t pid, int policy, const void *param);
extern int sys_sched_getscheduler(pid_t pid);
extern int sys_sched_yield(void);

/* 模块管理 */
extern int sys_insmod(const void *module_data, size_t size);
extern int sys_rmmod(const char *name);
extern int sys_lsmod(char *buf, size_t size);
extern int sys_modinfo(const char *name, char *buf, size_t size);

/* ========== 系统调用表 ========== */

/*
 * 全局系统调用表
 * 
 * 索引 = 系统调用号
 * 值 = 系统调用函数指针
 */
syscall_func_t syscall_table[MAX_SYSCALLS] = {
    [0]             = NULL,                           /* 保留 */
    [SYS_exit]      = (syscall_func_t)sys_exit,       /* 1 */
    [SYS_fork]      = (syscall_func_t)sys_fork,       /* 2 */
    [SYS_read]      = (syscall_func_t)sys_read,       /* 3 */
    [SYS_write]     = (syscall_func_t)sys_write,      /* 4 */
    [SYS_open]      = (syscall_func_t)sys_open,       /* 5 */
    [SYS_close]     = (syscall_func_t)sys_close,      /* 6 */
    [SYS_waitpid]   = (syscall_func_t)sys_waitpid,    /* 7 */
    [SYS_creat]     = (syscall_func_t)sys_creat,      /* 8 */
    [SYS_unlink]    = (syscall_func_t)sys_unlink,     /* 10 */
    [SYS_execve]    = (syscall_func_t)sys_execve,     /* 11 */
    [SYS_chdir]     = (syscall_func_t)sys_chdir,      /* 12 */
    [SYS_time]      = (syscall_func_t)sys_time,       /* 13 */
    [SYS_lseek]     = (syscall_func_t)sys_lseek,      /* 19 */
    [SYS_getpid]    = (syscall_func_t)sys_getpid,     /* 20 */
    [SYS_pause]     = (syscall_func_t)sys_pause,      /* 29 - POSIX暂停 */
    [SYS_nice]      = (syscall_func_t)sys_nice,       /* 34 - POSIX nice */
    [SYS_kill]      = (syscall_func_t)sys_kill,       /* 37 - POSIX信号发送 */
    [SYS_gettimeofday] = (syscall_func_t)sys_gettimeofday, /* 78 - POSIX时间 */
    [SYS_select]    = (syscall_func_t)sys_select,     /* 82 - POSIX select */
    [SYS_mkdir]     = (syscall_func_t)sys_mkdir,      /* 39 */
    [SYS_getpriority] = (syscall_func_t)sys_getpriority, /* 96 - POSIX getpriority */
    [SYS_setpriority] = (syscall_func_t)sys_setpriority, /* 97 - POSIX setpriority */
    [SYS_rmdir]     = (syscall_func_t)sys_rmdir,      /* 40 */
    [SYS_dup]       = (syscall_func_t)sys_dup,        /* 41 - POSIX dup */
    [SYS_pipe]      = (syscall_func_t)sys_pipe,       /* 42 - POSIX pipe */
    [SYS_brk]       = (syscall_func_t)sys_brk,        /* 45 */
    [SYS_signal]    = (syscall_func_t)sys_signal,     /* 48 - POSIX信号 */
    [SYS_ioctl]     = (syscall_func_t)sys_ioctl,      /* 54 - POSIX设备控制 */
    [SYS_fcntl]     = (syscall_func_t)sys_fcntl,      /* 55 - POSIX文件控制 */
    [SYS_dup2]      = (syscall_func_t)sys_dup2,       /* 63 - POSIX dup2 */
    [SYS_getppid]   = (syscall_func_t)sys_getppid,    /* 64 */
    [SYS_sigaction] = (syscall_func_t)sys_sigaction,  /* 67 - POSIX信号动作 */
    [SYS_mmap]      = (syscall_func_t)sys_mmap,       /* 90 */
    [SYS_munmap]    = (syscall_func_t)sys_munmap,     /* 91 */
    [SYS_ftruncate] = (syscall_func_t)sys_ftruncate,  /* 93 - POSIX ftruncate */
    [SYS_stat]      = (syscall_func_t)sys_stat,       /* 106 - POSIX stat */
    [SYS_lstat]     = (syscall_func_t)sys_lstat,      /* 107 - POSIX lstat */
    [SYS_fstat]     = (syscall_func_t)sys_fstat,      /* 108 - POSIX fstat */
    [SYS_sigprocmask] = (syscall_func_t)sys_sigprocmask, /* 126 - POSIX信号掩码 */
    [SYS_sched_setscheduler] = (syscall_func_t)sys_sched_setscheduler, /* 156 */
    [SYS_sched_getscheduler] = (syscall_func_t)sys_sched_getscheduler, /* 157 */
    [SYS_sched_yield] = (syscall_func_t)sys_sched_yield, /* 158 */
    [SYS_nanosleep] = (syscall_func_t)sys_nanosleep,  /* 162 - POSIX sleep */
    [SYS_poll]      = (syscall_func_t)sys_poll,       /* 168 - POSIX poll */
    [SYS_shm_open]  = (syscall_func_t)sys_shm_open,   /* 305 - POSIX shm_open */
    [SYS_shm_unlink] = (syscall_func_t)sys_shm_unlink, /* 306 - POSIX shm_unlink */
    
    /* 模块管理系统调用 */
    [SYS_insmod]    = (syscall_func_t)sys_insmod,      /* 307 - 加载内核模块 */
    [SYS_rmmod]     = (syscall_func_t)sys_rmmod,       /* 308 - 卸载内核模块 */
    [SYS_lsmod]     = (syscall_func_t)sys_lsmod,       /* 309 - 列出已加载模块 */
    [SYS_modinfo]   = (syscall_func_t)sys_modinfo,     /* 310 - 获取模块信息 */
};

