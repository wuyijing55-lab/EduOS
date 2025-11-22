/*
 * module_loader.c - 模块加载器
 * 
 * 处理ELF模块文件的加载、符号解析和重定位
 */

#include <module.h>
#include <kernel.h>
#include <string.h>
#include <mm/kmalloc.h>
#include <errno.h>
#include <elf.h>
#include <sync/spinlock.h>

/* 全局模块链表和锁 */
static LIST_HEAD(module_list);
static struct spinlock module_lock = SPINLOCK_INITIALIZER(module_lock);

/* ELF重定位类型（i386）*/
#define R_386_NONE      0   /* 无重定位 */
#define R_386_32        1   /* 直接32位 */
#define R_386_PC32      2   /* PC相对32位 */
#define R_386_GOT32     3   /* 32位GOT条目 */
#define R_386_PLT32     4   /* 32位PLT地址 */
#define R_386_COPY      5   /* 复制符号 */
#define R_386_GLOB_DAT  6   /* 32位GOT条目 */
#define R_386_JMP_SLOT  7   /* 32位PLT条目 */
#define R_386_RELATIVE  8   /* 相对调整 */

/* ELF重定位条目 */
typedef struct {
    uint32_t r_offset;      /* 重定位位置 */
    uint32_t r_info;        /* 符号索引和类型 */
} Elf32_Rel;

typedef struct {
    uint32_t r_offset;      /* 重定位位置 */
    uint32_t r_info;        /* 符号索引和类型 */
    int32_t r_addend;       /* 常量加数 */
} Elf32_Rela;

#define ELF32_R_SYM(i)    ((i) >> 8)
#define ELF32_R_TYPE(i)   ((i) & 0xff)

/* 模块加载上下文 */
struct module_load_ctx {
    const void *data;           /* 原始数据 */
    size_t size;                /* 数据大小 */
    
    Elf32_Ehdr *ehdr;           /* ELF头 */
    Elf32_Shdr *shdrs;          /* 节头表 */
    const char *shstrtab;       /* 节名字符串表 */
    
    Elf32_Sym *symtab;          /* 符号表 */
    uint32_t num_syms;          /* 符号数量 */
    const char *strtab;         /* 字符串表 */
    
    struct module *mod;         /* 模块结构 */
};

/**
 * 查找节
 */
static Elf32_Shdr *find_section(struct module_load_ctx *ctx, const char *name)
{
    for (int i = 0; i < ctx->ehdr->e_shnum; i++) {
        const char *section_name = ctx->shstrtab + ctx->shdrs[i].sh_name;
        if (strcmp(section_name, name) == 0) {
            return &ctx->shdrs[i];
        }
    }
    return NULL;
}

/**
 * 解析ELF头
 */
static int parse_elf_header(struct module_load_ctx *ctx)
{
    /* 检查ELF魔数 */
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)ctx->data;
    if (ehdr->e_ident[EI_MAG0] != ELFMAG0 ||
        ehdr->e_ident[EI_MAG1] != ELFMAG1 ||
        ehdr->e_ident[EI_MAG2] != ELFMAG2 ||
        ehdr->e_ident[EI_MAG3] != ELFMAG3) {
        kprintf("[Module] Invalid ELF magic\n");
        return -ENOEXEC;
    }
    
    /* 检查ELF类型 */
    if (ehdr->e_type != ET_REL) {
        kprintf("[Module] Not a relocatable ELF file\n");
        return -ENOEXEC;
    }
    
    /* 检查架构 */
    if (ehdr->e_machine != EM_386) {
        kprintf("[Module] Not an i386 ELF file\n");
        return -ENOEXEC;
    }
    
    ctx->ehdr = ehdr;
    ctx->shdrs = (Elf32_Shdr *)((uint8_t *)ctx->data + ehdr->e_shoff);
    
    /* 获取节名字符串表 */
    if (ehdr->e_shstrndx >= ehdr->e_shnum) {
        kprintf("[Module] Invalid section string table index\n");
        return -ENOEXEC;
    }
    ctx->shstrtab = (const char *)ctx->data + ctx->shdrs[ehdr->e_shstrndx].sh_offset;
    
    return 0;
}

/**
 * 加载符号表
 */
static int load_symbols(struct module_load_ctx *ctx)
{
    /* 查找符号表节 */
    Elf32_Shdr *symtab_shdr = find_section(ctx, ".symtab");
    if (!symtab_shdr) {
        kprintf("[Module] No symbol table found\n");
        return -ENOEXEC;
    }
    
    ctx->symtab = (Elf32_Sym *)((uint8_t *)ctx->data + symtab_shdr->sh_offset);
    ctx->num_syms = symtab_shdr->sh_size / sizeof(Elf32_Sym);
    
    /* 获取字符串表 */
    if (symtab_shdr->sh_link >= ctx->ehdr->e_shnum) {
        kprintf("[Module] Invalid string table index\n");
        return -ENOEXEC;
    }
    Elf32_Shdr *strtab_shdr = &ctx->shdrs[symtab_shdr->sh_link];
    ctx->strtab = (const char *)ctx->data + strtab_shdr->sh_offset;
    
    return 0;
}

/**
 * 分配模块内存
 */
static int allocate_module_memory(struct module_load_ctx *ctx)
{
    uint32_t core_size = 0;
    
    /* 计算需要的内存大小 */
    for (int i = 0; i < ctx->ehdr->e_shnum; i++) {
        Elf32_Shdr *shdr = &ctx->shdrs[i];
        
        /* 只加载需要的节（代码、数据等）*/
        if (!(shdr->sh_flags & SHF_ALLOC)) {
            continue;
        }
        
        /* 对齐 */
        if (shdr->sh_addralign > 1) {
            core_size = (core_size + shdr->sh_addralign - 1) & 
                        ~(shdr->sh_addralign - 1);
        }
        
        core_size += shdr->sh_size;
    }
    
    /* 分配内存 */
    void *module_core = kmalloc(core_size);
    if (!module_core) {
        kprintf("[Module] Failed to allocate module memory (%u bytes)\n", core_size);
        return -ENOMEM;
    }
    
    memset(module_core, 0, core_size);
    
    ctx->mod->module_core = module_core;
    ctx->mod->core_size = core_size;
    
    kprintf("[Module] Allocated %u bytes for module\n", core_size);
    return 0;
}

/**
 * 加载节内容
 */
static int load_sections(struct module_load_ctx *ctx)
{
    uint8_t *dest = (uint8_t *)ctx->mod->module_core;
    uint32_t offset = 0;
    
    /* 加载所有需要的节 */
    for (int i = 0; i < ctx->ehdr->e_shnum; i++) {
        Elf32_Shdr *shdr = &ctx->shdrs[i];
        
        if (!(shdr->sh_flags & SHF_ALLOC)) {
            shdr->sh_addr = 0;  /* 标记为未加载 */
            continue;
        }
        
        /* 对齐 */
        if (shdr->sh_addralign > 1) {
            offset = (offset + shdr->sh_addralign - 1) & 
                     ~(shdr->sh_addralign - 1);
        }
        
        /* 记录节的加载地址 */
        shdr->sh_addr = (uint32_t)(dest + offset);
        
        /* 复制节内容 */
        if (shdr->sh_type != SHT_NOBITS) {
            memcpy(dest + offset, 
                   (uint8_t *)ctx->data + shdr->sh_offset,
                   shdr->sh_size);
        }
        
        offset += shdr->sh_size;
    }
    
    return 0;
}

/**
 * 解析符号
 */
static uint32_t resolve_symbol(struct module_load_ctx *ctx, uint32_t sym_idx)
{
    if (sym_idx >= ctx->num_syms) {
        return 0;
    }
    
    Elf32_Sym *sym = &ctx->symtab[sym_idx];
    
    /* 如果符号已定义在模块中 */
    if (sym->st_shndx != SHN_UNDEF && sym->st_shndx < ctx->ehdr->e_shnum) {
        return ctx->shdrs[sym->st_shndx].sh_addr + sym->st_value;
    }
    
    /* 未定义符号，需要从内核符号表查找 */
    const char *sym_name = ctx->strtab + sym->st_name;
    uint32_t addr = module_find_symbol(sym_name);
    
    if (addr == 0) {
        kprintf("[Module] Undefined symbol: %s\n", sym_name);
    }
    
    return addr;
}

/**
 * 执行重定位
 */
static int apply_relocations(struct module_load_ctx *ctx)
{
    /* 遍历所有重定位节 */
    for (int i = 0; i < ctx->ehdr->e_shnum; i++) {
        Elf32_Shdr *shdr = &ctx->shdrs[i];
        
        if (shdr->sh_type != SHT_REL && shdr->sh_type != SHT_RELA) {
            continue;
        }
        
        /* 获取目标节 */
        if (shdr->sh_info >= ctx->ehdr->e_shnum) {
            continue;
        }
        Elf32_Shdr *target = &ctx->shdrs[shdr->sh_info];
        
        if (!(target->sh_flags & SHF_ALLOC)) {
            continue;  /* 跳过未加载的节 */
        }
        
        /* 处理重定位条目 */
        uint32_t num_rels = shdr->sh_size / shdr->sh_entsize;
        Elf32_Rel *rels = (Elf32_Rel *)((uint8_t *)ctx->data + shdr->sh_offset);
        
        for (uint32_t j = 0; j < num_rels; j++) {
            uint32_t sym_idx = ELF32_R_SYM(rels[j].r_info);
            uint32_t type = ELF32_R_TYPE(rels[j].r_info);
            uint32_t *loc = (uint32_t *)(target->sh_addr + rels[j].r_offset);
            
            /* 解析符号 */
            uint32_t sym_addr = resolve_symbol(ctx, sym_idx);
            if (sym_addr == 0 && sym_idx != 0) {
                return -ENOENT;
            }
            
            /* 应用重定位 */
            switch (type) {
                case R_386_NONE:
                    break;
                    
                case R_386_32:
                    *loc += sym_addr;
                    break;
                    
                case R_386_PC32:
                    *loc += sym_addr - (uint32_t)loc;
                    break;
                    
                default:
                    kprintf("[Module] Unsupported relocation type: %u\n", type);
                    return -ENOEXEC;
            }
        }
    }
    
    return 0;
}

/**
 * 提取模块信息
 */
static void extract_module_info(struct module_load_ctx *ctx)
{
    /* 查找.modinfo节 */
    Elf32_Shdr *modinfo = find_section(ctx, ".modinfo");
    if (!modinfo) {
        return;
    }
    
    const char *info = (const char *)ctx->data + modinfo->sh_offset;
    const char *end = info + modinfo->sh_size;
    
    /* 解析模块信息 */
    while (info < end) {
        if (strncmp(info, "license=", 8) == 0) {
            ctx->mod->license = info + 8;
        } else if (strncmp(info, "author=", 7) == 0) {
            ctx->mod->author = info + 7;
        } else if (strncmp(info, "description=", 12) == 0) {
            ctx->mod->description = info + 12;
        } else if (strncmp(info, "version=", 8) == 0) {
            ctx->mod->version = info + 8;
        }
        
        /* 移动到下一个字符串 */
        info += strlen(info) + 1;
    }
}

/**
 * 加载模块
 */
struct module *module_load(const void *data, size_t size)
{
    if (!data || size == 0) {
        return NULL;
    }
    
    kprintf("[Module] Loading module from memory (%zu bytes)...\n", size);
    
    /* 创建加载上下文 */
    struct module_load_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.data = data;
    ctx.size = size;
    
    /* 分配模块结构 */
    struct module *mod = kmalloc(sizeof(struct module));
    if (!mod) {
        kprintf("[Module] Failed to allocate module structure\n");
        return NULL;
    }
    memset(mod, 0, sizeof(struct module));
    ctx.mod = mod;
    
    /* 解析ELF头 */
    if (parse_elf_header(&ctx) < 0) {
        goto error;
    }
    
    /* 加载符号表 */
    if (load_symbols(&ctx) < 0) {
        goto error;
    }
    
    /* 分配模块内存 */
    if (allocate_module_memory(&ctx) < 0) {
        goto error;
    }
    
    /* 加载节内容 */
    if (load_sections(&ctx) < 0) {
        goto error;
    }
    
    /* 执行重定位 */
    if (apply_relocations(&ctx) < 0) {
        goto error;
    }
    
    /* 提取模块信息 */
    extract_module_info(&ctx);
    
    /* 查找初始化和退出函数 */
    for (uint32_t i = 0; i < ctx.num_syms; i++) {
        const char *name = ctx.strtab + ctx.symtab[i].st_name;
        if (strcmp(name, "__module_init") == 0) {
            mod->init = (int (*)(void))resolve_symbol(&ctx, i);
        } else if (strcmp(name, "__module_exit") == 0) {
            mod->exit = (void (*)(void))resolve_symbol(&ctx, i);
        }
    }
    
    /* 设置模块名称（从文件名或默认）*/
    snprintf(mod->name, sizeof(mod->name), "module_%p", mod);
    
    /* 设置模块状态 */
    mod->state = MODULE_STATE_COMING;
    INIT_LIST_HEAD(&mod->list);
    
    /* 调用初始化函数 */
    if (mod->init) {
        kprintf("[Module] Calling module init function...\n");
        int ret = mod->init();
        if (ret < 0) {
            kprintf("[Module] Module init failed: %d\n", ret);
            goto error;
        }
    }
    
    /* 标记为已加载 */
    mod->state = MODULE_STATE_LIVE;
    
    /* 添加到模块链表 */
    spin_lock(&module_lock);
    list_add(&mod->list, &module_list);
    spin_unlock(&module_lock);
    
    kprintf("[Module] Module loaded successfully: %s\n", mod->name);
    if (mod->description) {
        kprintf("[Module]   Description: %s\n", mod->description);
    }
    if (mod->author) {
        kprintf("[Module]   Author: %s\n", mod->author);
    }
    if (mod->license) {
        kprintf("[Module]   License: %s\n", mod->license);
    }
    
    return mod;

error:
    if (mod) {
        if (mod->module_core) {
            kfree(mod->module_core);
        }
        kfree(mod);
    }
    return NULL;
}

