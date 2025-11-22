/*
 * module.h - 内核模块系统
 * 
 * 类似Linux的可加载内核模块（LKM）系统
 * 支持动态加载/卸载驱动程序
 */

#ifndef MODULE_H
#define MODULE_H

#include <types.h>
#include <list.h>

/* 模块状态 */
enum module_state {
    MODULE_STATE_LIVE,      /* 模块已加载并运行 */
    MODULE_STATE_COMING,    /* 模块正在加载 */
    MODULE_STATE_GOING,     /* 模块正在卸载 */
    MODULE_STATE_UNFORMED,  /* 模块未完全形成 */
};

/* 模块符号 */
struct kernel_symbol {
    uint32_t value;         /* 符号地址 */
    const char *name;       /* 符号名称 */
};

/* 模块信息 */
struct module {
    /* 基本信息 */
    char name[64];          /* 模块名称 */
    enum module_state state; /* 模块状态 */
    
    /* 内存布局 */
    void *module_core;      /* 模块核心代码/数据 */
    uint32_t core_size;     /* 核心大小 */
    void *module_init;      /* 初始化代码/数据 */
    uint32_t init_size;     /* 初始化大小 */
    
    /* 符号表 */
    struct kernel_symbol *syms;     /* 导出的符号 */
    uint32_t num_syms;              /* 符号数量 */
    
    /* 依赖关系 */
    struct list_head list;          /* 模块链表节点 */
    uint32_t refcnt;                /* 引用计数 */
    
    /* 初始化和清理函数 */
    int (*init)(void);              /* 模块初始化函数 */
    void (*exit)(void);             /* 模块退出函数 */
    
    /* 其他信息 */
    const char *version;            /* 版本信息 */
    const char *author;             /* 作者 */
    const char *description;        /* 描述 */
    const char *license;            /* 许可证 */
};

/* 模块初始化/退出宏 */
#define module_init(initfn) \
    int __module_init(void) __attribute__((alias(#initfn)));

#define module_exit(exitfn) \
    void __module_exit(void) __attribute__((alias(#exitfn)));

/* 模块信息宏 */
#define MODULE_LICENSE(license) \
    static const char __module_license[] __attribute__((section(".modinfo"))) = \
        "license=" license

#define MODULE_AUTHOR(author) \
    static const char __module_author[] __attribute__((section(".modinfo"))) = \
        "author=" author

#define MODULE_DESCRIPTION(desc) \
    static const char __module_description[] __attribute__((section(".modinfo"))) = \
        "description=" desc

#define MODULE_VERSION(version) \
    static const char __module_version[] __attribute__((section(".modinfo"))) = \
        "version=" version

/* 符号导出宏 */
#define EXPORT_SYMBOL(sym) \
    static const struct kernel_symbol __ksymtab_##sym \
    __attribute__((section("__ksymtab"), used)) = { \
        .value = (uint32_t)&sym, \
        .name = #sym \
    }

#define EXPORT_SYMBOL_GPL(sym) EXPORT_SYMBOL(sym)

/* 模块管理接口 */

/**
 * 初始化模块系统
 */
void module_init_system(void);

/**
 * 加载模块
 * @param data: 模块ELF数据
 * @param size: 数据大小
 * @return: 成功返回模块指针，失败返回NULL
 */
struct module *module_load(const void *data, size_t size);

/**
 * 卸载模块
 * @param mod: 模块指针
 * @return: 成功返回0，失败返回负数错误码
 */
int module_unload(struct module *mod);

/**
 * 根据名称查找模块
 * @param name: 模块名称
 * @return: 找到返回模块指针，否则返回NULL
 */
struct module *module_find_by_name(const char *name);

/**
 * 查找内核符号
 * @param name: 符号名称
 * @return: 找到返回符号地址，否则返回0
 */
uint32_t module_find_symbol(const char *name);

/**
 * 增加模块引用计数
 * @param mod: 模块指针
 */
void module_get(struct module *mod);

/**
 * 减少模块引用计数
 * @param mod: 模块指针
 */
void module_put(struct module *mod);

/**
 * 列出所有已加载的模块
 * @param buf: 输出缓冲区
 * @param size: 缓冲区大小
 * @return: 写入的字节数
 */
int module_list_all(char *buf, size_t size);

#endif // MODULE_H

