/*
 * Server-side registry management
 *
 * Copyright (C) 1999 Alexandre Julliard
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

/* To do:
 * - symbolic links
 */

#include "config.h"

#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef HAVE_SYS_PERSONALITY_H
#include <sys/personality.h>
#endif

#include "ntstatus.h"
#include "object.h"
#include "file.h"
#include "handle.h"
#include "request.h"
#include "process.h"
#include "unicode.h"
#include "security.h"

#include "winternl.h"

struct notify
{
    struct list       entry;    /* entry in list of notifications */
    struct event    **events;   /* events to set when changing this key */
    unsigned int      event_count; /* number of events */
    int               subtree;  /* true if subtree notification */
    unsigned int      filter;   /* which events to notify on */
    obj_handle_t      hkey;     /* hkey associated with this notification */
    struct process   *process;  /* process in which the hkey is valid */
};

static inline int ascii_isspace( char ch )
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' ||
           ch == '\v' || ch == '\f';
}

static inline int ascii_isxdigit( char ch )
{
    unsigned char c = (unsigned char)ch;

    return (c >= '0' && c <= '9') || ((c | 0x20) >= 'a' && (c | 0x20) <= 'f');
}

static inline int ascii_isdigit( char ch )
{
    unsigned char c = (unsigned char)ch;

    return c >= '0' && c <= '9';
}

static inline unsigned int hex_value( char ch )
{
    unsigned char c = (unsigned char)ch;

    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return c - 'a' + 10;
}

/* return the value of a hex digit, or -1 if the char is not a hex digit */
static inline int hex_digit( char ch )
{
    unsigned char c = (unsigned char)ch;
    unsigned int d = c - '0';

    if (d <= 9) return (int)d;
    d = (c | 0x20) - 'a';
    if (d <= 5) return (int)(d + 10);
    return -1;
}

static const WCHAR key_name[] = {'K','e','y'};

#define REG_SHM_MAGIC          0x52475348u
#define REG_SHM_VERSION        3u
#define REG_SHM_VAL_BUCKETS    2048u
#define REG_SHM_VAL_WAYS       4u
#define REG_SHM_VAL_SLOTS      (REG_SHM_VAL_BUCKETS * REG_SHM_VAL_WAYS)
#define REG_SHM_HANDLE_BUCKETS 1024u
#define REG_SHM_HANDLE_WAYS    4u
#define REG_SHM_HANDLE_SLOTS   (REG_SHM_HANDLE_BUCKETS * REG_SHM_HANDLE_WAYS)
#define REG_SHM_NEG_BUCKETS    512u
#define REG_SHM_NEG_WAYS       4u
#define REG_SHM_NEG_SLOTS      (REG_SHM_NEG_BUCKETS * REG_SHM_NEG_WAYS)
#define REG_SHM_VAL_MAX_NAME   128u
#define REG_SHM_VAL_MAX_DATA   256u
#define REG_SHM_NEG_MAX_NAME   256u
#define REG_SHM_ENUM_BUCKETS   8u
#define REG_SHM_ENUM_WAYS      2u
#define REG_SHM_ENUM_SLOTS     (REG_SHM_ENUM_BUCKETS * REG_SHM_ENUM_WAYS)
#define REG_SHM_ENUM_MAX_NAME  128u
#define REG_SHM_ENUM_MAX_CLASS 128u
#define REG_SHM_ENUM_MAX_DATA  1024u
#define REG_SHM_ENUM_MAX_VALS  3072u
#define REG_SHM_ENUM_MAX_SUBKEYS 24u
#define REG_SHM_KEY_BUCKETS    2048u
#define REG_SHM_KEY_WAYS       4u
#define REG_SHM_KEY_SLOTS      (REG_SHM_KEY_BUCKETS * REG_SHM_KEY_WAYS)
#define REG_SHM_ENUM_FLAG_VALS    0x01u
#define REG_SHM_ENUM_FLAG_SUBKEYS 0x02u
#define REG_SHM_ENUM_FLAG_SELF    0x04u

struct reg_shm_val_slot
{
    uint32_t seq;
    uint32_t status;
    uint64_t key_id;
    uint64_t epoch;
    uint32_t type;
    uint32_t name_len;
    uint32_t data_len;
    uint32_t pad;
    WCHAR    name[REG_SHM_VAL_MAX_NAME / sizeof(WCHAR)];
    BYTE     data[REG_SHM_VAL_MAX_DATA];
};

struct reg_shm_handle_slot
{
    uint32_t seq;
    uint32_t pid;
    uint32_t handle;
    uint32_t can_query;
    uint64_t key_id;
};

struct reg_shm_neg_open_slot
{
    uint32_t seq;
    uint32_t wow_flags;
    uint64_t parent_key_id;
    uint64_t tree_epoch;
    uint32_t name_len;
    uint32_t pad;
    WCHAR    name[REG_SHM_NEG_MAX_NAME / sizeof(WCHAR)];
};

struct reg_shm_enum_val
{
    uint32_t type;
    uint32_t name_len;
    uint32_t data_len;
    uint32_t pad;
    WCHAR    name[REG_SHM_ENUM_MAX_NAME / sizeof(WCHAR)];
    BYTE     data[REG_SHM_ENUM_MAX_DATA];
};

struct reg_shm_enum_sub
{
    int64_t  modif;
    uint32_t name_len;
    uint32_t class_len;
    WCHAR    name[REG_SHM_ENUM_MAX_NAME / sizeof(WCHAR)];
    WCHAR    class[REG_SHM_ENUM_MAX_CLASS / sizeof(WCHAR)];
};

struct reg_shm_key_slot
{
    uint32_t seq;
    uint32_t val_epoch;
    uint32_t tree_epoch;
    uint32_t pad;
    uint64_t key_id;
    uint64_t val_bloom;
    uint64_t subkey_bloom;
};

struct reg_shm_enum_slot
{
    uint32_t seq;
    uint32_t flags;
    uint64_t key_id;
    uint32_t val_epoch;
    uint32_t tree_epoch;
    int64_t  modif;
    uint32_t val_count;
    uint32_t subkey_count;
    uint32_t max_subkey;
    uint32_t max_class;
    uint32_t max_value;
    uint32_t max_data;
    uint32_t self_name_len;
    uint32_t self_class_len;
    uint32_t pad;
    WCHAR    self_name[REG_SHM_ENUM_MAX_NAME / sizeof(WCHAR)];
    WCHAR    self_class[REG_SHM_ENUM_MAX_CLASS / sizeof(WCHAR)];
    struct reg_shm_enum_val vals[REG_SHM_ENUM_MAX_VALS];
    struct reg_shm_enum_sub subkeys[REG_SHM_ENUM_MAX_SUBKEYS];
};

struct reg_shm
{
    uint32_t magic;
    uint32_t version;
    uint64_t val_epoch;
    uint64_t tree_epoch;
    uint32_t rr_val;
    uint32_t rr_handle;
    uint32_t rr_neg;
    uint32_t rr_enum;
    uint32_t rr_key;
    uint64_t key_gen;
    uint32_t pad[4];
    struct reg_shm_val_slot      val_table[REG_SHM_VAL_SLOTS];
    struct reg_shm_handle_slot   handle_map[REG_SHM_HANDLE_SLOTS];
    struct reg_shm_neg_open_slot neg_open_cache[REG_SHM_NEG_SLOTS];
    struct reg_shm_enum_slot     enum_table[REG_SHM_ENUM_SLOTS];
    struct reg_shm_key_slot      key_table[REG_SHM_KEY_SLOTS];
};

static struct reg_shm *reg_shm = NULL;

static inline uint64_t reg_shm_hash_name_icase( uint64_t seed, const WCHAR *str, uint32_t len_bytes )
{
    uint64_t h = seed;
    uint32_t count = len_bytes / sizeof(WCHAR);

    while (count--)
    {
        WCHAR ch = *str++;
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        else if (ch >= 0x80) ch = 0x80;
        h ^= ch;
        h *= 0x100000001b3ULL;
    }
    return h;
}

static inline void reg_shm_write_begin( uint32_t *seq )
{
    uint32_t s = *seq;
    if (s & 1) s++;
    __atomic_store_n( seq, s + 1, __ATOMIC_RELAXED );
    __atomic_thread_fence( __ATOMIC_SEQ_CST );
}

static inline void reg_shm_write_end( uint32_t *seq )
{
    uint32_t s = *seq;
    __atomic_store_n( seq, s + 1, __ATOMIC_RELEASE );
}

static inline void reg_shm_bump_val_epoch(void)
{
    if (!reg_shm) return;
    __atomic_fetch_add( &reg_shm->val_epoch, 1, __ATOMIC_RELEASE );
}

static inline void reg_shm_bump_tree_epoch(void)
{
    if (!reg_shm) return;
    __atomic_fetch_add( &reg_shm->tree_epoch, 1, __ATOMIC_RELEASE );
}

static inline uint64_t reg_shm_bloom_mask( const WCHAR *str, data_size_t len )
{
    uint64_t h = reg_shm_hash_name_icase( 0x517cc1b727220a95ULL, str, len );
    return (1ULL << (h & 63)) | (1ULL << ((h >> 6) & 63));
}

/* find (creating if needed) the per-key epoch slot for a key id */
static struct reg_shm_key_slot *reg_shm_get_key_slot( uint64_t key_id )
{
    uint32_t bucket, i, target;
    uint64_t h, gen;
    struct reg_shm_key_slot *slot;

    if (!reg_shm || !key_id) return NULL;
    h = key_id * 0x9e3779b97f4a7c15ULL;
    bucket = (uint32_t)(h & (REG_SHM_KEY_BUCKETS - 1)) * REG_SHM_KEY_WAYS;

    for (i = 0; i < REG_SHM_KEY_WAYS; i++)
    {
        slot = &reg_shm->key_table[bucket + i];
        if (slot->key_id == key_id) return slot;
        if (!slot->key_id)
        {
            gen = ++reg_shm->key_gen;
            reg_shm_write_begin( &slot->seq );
            slot->key_id = key_id;
            slot->val_epoch = gen;
            slot->tree_epoch = gen;
            slot->val_bloom = ~0ULL;
            slot->subkey_bloom = ~0ULL;
            reg_shm_write_end( &slot->seq );
            return slot;
        }
    }
    target = bucket + (reg_shm->rr_key++ & (REG_SHM_KEY_WAYS - 1));
    slot = &reg_shm->key_table[target];
    gen = ++reg_shm->key_gen;
    reg_shm_write_begin( &slot->seq );
    slot->key_id = key_id;
    slot->val_epoch = gen;
    slot->tree_epoch = gen;
    slot->val_bloom = ~0ULL;
    slot->subkey_bloom = ~0ULL;
    reg_shm_write_end( &slot->seq );
    return slot;
}

static void reg_shm_touch_val( uint64_t key_id )
{
    struct reg_shm_key_slot *slot = reg_shm_get_key_slot( key_id );
    if (!slot) return;
    reg_shm_write_begin( &slot->seq );
    slot->val_epoch++;
    slot->val_bloom = ~0ULL;
    reg_shm_write_end( &slot->seq );
}

static void reg_shm_touch_tree( uint64_t key_id )
{
    struct reg_shm_key_slot *slot = reg_shm_get_key_slot( key_id );
    if (!slot) return;
    reg_shm_write_begin( &slot->seq );
    slot->tree_epoch++;
    slot->subkey_bloom = ~0ULL;
    reg_shm_write_end( &slot->seq );
}

static void reg_shm_get_key_epochs( uint64_t key_id, uint32_t *val_epoch, uint32_t *tree_epoch )
{
    struct reg_shm_key_slot *slot = reg_shm_get_key_slot( key_id );
    uint32_t s1, s2;

    *val_epoch = *tree_epoch = 0;
    if (!slot) return;
    do
    {
        s1 = __atomic_load_n( &slot->seq, __ATOMIC_ACQUIRE );
        __atomic_thread_fence( __ATOMIC_ACQUIRE );
        *val_epoch = slot->val_epoch;
        *tree_epoch = slot->tree_epoch;
        s2 = __atomic_load_n( &slot->seq, __ATOMIC_ACQUIRE );
    } while (s1 != s2);
}

static void reg_shm_set_handle( process_id_t pid, obj_handle_t handle, uint64_t key_id, uint32_t can_query )
{
    uint32_t bucket, i, target;
    uint64_t h;

    if (!reg_shm || !handle || !key_id) return;
    h = ((uint64_t)pid * 0x9e3779b97f4a7c15ULL) ^ ((uint64_t)handle * 0xbf58476d1ce4e5b9ULL);
    bucket = (uint32_t)(h & (REG_SHM_HANDLE_BUCKETS - 1)) * REG_SHM_HANDLE_WAYS;

    target = bucket + (reg_shm->rr_handle++ & (REG_SHM_HANDLE_WAYS - 1));
    for (i = 0; i < REG_SHM_HANDLE_WAYS; i++)
    {
        struct reg_shm_handle_slot *slot = &reg_shm->handle_map[bucket + i];
        if ((slot->pid == pid && slot->handle == handle) || !slot->key_id)
        {
            target = bucket + i;
            break;
        }
    }

    {
        struct reg_shm_handle_slot *slot = &reg_shm->handle_map[target];
        reg_shm_write_begin( &slot->seq );
        slot->pid = pid;
        slot->handle = handle;
        slot->can_query = can_query;
        slot->key_id = key_id;
        reg_shm_write_end( &slot->seq );
    }
}

static void reg_shm_clear_handle( process_id_t pid, obj_handle_t handle )
{
    uint32_t bucket, i;
    uint64_t h;

    if (!reg_shm || !handle) return;
    h = ((uint64_t)pid * 0x9e3779b97f4a7c15ULL) ^ ((uint64_t)handle * 0xbf58476d1ce4e5b9ULL);
    bucket = (uint32_t)(h & (REG_SHM_HANDLE_BUCKETS - 1)) * REG_SHM_HANDLE_WAYS;

    for (i = 0; i < REG_SHM_HANDLE_WAYS; i++)
    {
        struct reg_shm_handle_slot *slot = &reg_shm->handle_map[bucket + i];
        if (slot->pid == pid && slot->handle == handle && slot->key_id)
        {
            reg_shm_write_begin( &slot->seq );
            slot->key_id = 0;
            slot->pid = 0;
            slot->handle = 0;
            slot->can_query = 0;
            reg_shm_write_end( &slot->seq );
        }
    }
}

static void reg_shm_put_val( uint64_t key_id, uint32_t key_val_epoch, uint32_t status, uint32_t type,
                             const WCHAR *name, data_size_t name_len,
                             const void *data, data_size_t data_len )
{
    uint32_t bucket, i, target;
    uint64_t h, epoch;

    if (!reg_shm || !key_id || !key_val_epoch || name_len > REG_SHM_VAL_MAX_NAME) return;
    epoch = ((uint64_t)(uint32_t)reg_shm->val_epoch << 32) | key_val_epoch;
    h = reg_shm_hash_name_icase( key_id, name, name_len );
    bucket = (uint32_t)(h & (REG_SHM_VAL_BUCKETS - 1)) * REG_SHM_VAL_WAYS;

    target = bucket + (reg_shm->rr_val++ & (REG_SHM_VAL_WAYS - 1));
    for (i = 0; i < REG_SHM_VAL_WAYS; i++)
    {
        struct reg_shm_val_slot *slot = &reg_shm->val_table[bucket + i];
        if (slot->key_id == key_id && slot->name_len == name_len &&
            (!name_len || !memicmp_strW( slot->name, name, name_len )))
        {
            target = bucket + i;
            break;
        }
        if (slot->epoch != epoch || !slot->key_id)
            target = bucket + i;
    }

    {
        struct reg_shm_val_slot *slot = &reg_shm->val_table[target];
        reg_shm_write_begin( &slot->seq );
        slot->status = status;
        slot->key_id = key_id;
        slot->epoch = epoch;
        slot->type = type;
        slot->name_len = name_len;
        slot->data_len = data_len;
        if (name_len) memcpy( slot->name, name, name_len );
        if (status == STATUS_SUCCESS && data && data_len)
            memcpy( slot->data, data, min( data_len, REG_SHM_VAL_MAX_DATA ) );
        reg_shm_write_end( &slot->seq );
    }
}

static void reg_shm_invalidate_val( uint64_t key_id, const WCHAR *name, data_size_t name_len )
{
    uint32_t bucket, i;
    uint64_t h;

    if (!reg_shm || !key_id || name_len > REG_SHM_VAL_MAX_NAME) return;
    h = reg_shm_hash_name_icase( key_id, name, name_len );
    bucket = (uint32_t)(h & (REG_SHM_VAL_BUCKETS - 1)) * REG_SHM_VAL_WAYS;

    for (i = 0; i < REG_SHM_VAL_WAYS; i++)
    {
        struct reg_shm_val_slot *slot = &reg_shm->val_table[bucket + i];
        if (slot->key_id == key_id && slot->name_len == name_len &&
            (!name_len || !memicmp_strW( slot->name, name, name_len )))
        {
            reg_shm_write_begin( &slot->seq );
            slot->key_id = 0;
            slot->epoch = 0;
            reg_shm_write_end( &slot->seq );
        }
    }
}

static void reg_shm_set_neg_open( uint64_t parent_key_id, uint32_t wow_flags,
                                  const WCHAR *name, data_size_t name_len )
{
    uint32_t bucket, i, target;
    uint64_t h, epoch;

    if (!reg_shm || !name_len || name_len > REG_SHM_NEG_MAX_NAME) return;
    epoch = reg_shm->tree_epoch;
    h = reg_shm_hash_name_icase( parent_key_id ^ ((uint64_t)wow_flags * 0x9e3779b97f4a7c15ULL), name, name_len );
    bucket = (uint32_t)(h & (REG_SHM_NEG_BUCKETS - 1)) * REG_SHM_NEG_WAYS;

    target = bucket + (reg_shm->rr_neg++ & (REG_SHM_NEG_WAYS - 1));
    for (i = 0; i < REG_SHM_NEG_WAYS; i++)
    {
        struct reg_shm_neg_open_slot *slot = &reg_shm->neg_open_cache[bucket + i];
        if (slot->parent_key_id == parent_key_id && slot->wow_flags == wow_flags &&
            slot->name_len == name_len && !memicmp_strW( slot->name, name, name_len ))
        {
            target = bucket + i;
            break;
        }
        if (slot->tree_epoch != epoch || !slot->name_len)
            target = bucket + i;
    }

    {
        struct reg_shm_neg_open_slot *slot = &reg_shm->neg_open_cache[target];
        reg_shm_write_begin( &slot->seq );
        slot->wow_flags = wow_flags;
        slot->parent_key_id = parent_key_id;
        slot->tree_epoch = epoch;
        slot->name_len = name_len;
        memcpy( slot->name, name, name_len );
        reg_shm_write_end( &slot->seq );
    }
}

static void init_reg_shm(void)
{
    void *ptr;

    if (!(ptr = server_create_shm_arena( "reg_shm", sizeof(struct reg_shm) ))) return;

    reg_shm = ptr;
    memset( reg_shm, 0, sizeof(*reg_shm) );
    reg_shm->val_epoch = 1;
    reg_shm->tree_epoch = 1;
    reg_shm->version = REG_SHM_VERSION;
    __atomic_store_n( &reg_shm->magic, REG_SHM_MAGIC, __ATOMIC_RELEASE );
}

struct type_descr key_type =
{
    { key_name, sizeof(key_name) },   /* name */
    KEY_ALL_ACCESS | SYNCHRONIZE,     /* valid_access */
    {                                 /* mapping */
        STANDARD_RIGHTS_READ | KEY_NOTIFY | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE,
        STANDARD_RIGHTS_WRITE | KEY_CREATE_SUB_KEY | KEY_SET_VALUE,
        STANDARD_RIGHTS_EXECUTE | KEY_CREATE_LINK | KEY_NOTIFY | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE,
        KEY_ALL_ACCESS
    },
};

/* a registry key */
struct key
{
    struct object     obj;         /* object header */
    WCHAR            *class;       /* key class */
    data_size_t       classlen;    /* length of class name */
    int               last_subkey; /* last in use subkey */
    int               nb_subkeys;  /* count of allocated subkeys */
    struct key      **subkeys;     /* subkeys array */
    struct key       *wow6432node; /* Wow6432Node subkey */
    int               last_value;  /* last in use value */
    int               nb_values;   /* count of allocated values in array */
    struct key_value *values;      /* values array */
    unsigned int      flags;       /* flags */
    timeout_t         modif;       /* last modification time */
    uint64_t          key_id;      /* canonical case-insensitive path hash */
    uint64_t          val_bloom;   /* cached bloom mask of value names */
    uint64_t          subkey_bloom;/* cached bloom mask of subkey names */
    bool              bloom_valid; /* cached bloom masks are up to date */
    struct list       notify_list; /* list of notifications */
};

static inline uint64_t compute_key_id( const struct key *parent, const WCHAR *name, data_size_t len )
{
    uint64_t seed = parent ? parent->key_id : 0xcbf29ce484222325ULL;
    uint64_t h = reg_shm_hash_name_icase( seed ^ 0x9e3779b97f4a7c15ULL, name, len );
    return h ? h : 1;
}

/* key flags */
#define KEY_VOLATILE 0x0001  /* key is volatile (not saved to disk) */
#define KEY_DELETED  0x0002  /* key has been deleted */
#define KEY_DIRTY    0x0004  /* key has been modified */
#define KEY_SYMLINK  0x0008  /* key is a symbolic link */
#define KEY_WOWSHARE 0x0010  /* key is a Wow64 shared key (used for Software\Classes) */
#define KEY_PREDEF   0x0020  /* key is marked as predefined */

#define OBJ_KEY_WOW64 0x100000 /* magic flag added to attributes for WoW64 redirection */

/* a key value */
struct key_value
{
    WCHAR            *name;    /* value name */
    unsigned short    namelen; /* length of value name */
    unsigned int      type;    /* value type */
    data_size_t       len;     /* value data length in bytes */
    void             *data;    /* pointer to value data */
};

#define MIN_SUBKEYS  8   /* min. number of allocated subkeys per key */
#define MIN_VALUES   8   /* min. number of allocated values per key */

#define MAX_NAME_LEN  256    /* max. length of a key name */
#define MAX_VALUE_LEN 16383  /* max. length of a value name */

/* the root of the registry tree */
static struct key *root_key;

static const timeout_t ticks_1601_to_1970 = (timeout_t)86400 * (369 * 365 + 89) * TICKS_PER_SEC;
static const timeout_t save_period = 30 * -TICKS_PER_SEC;  /* delay between periodic saves */
static struct timeout_user *save_timeout_user;  /* saving timer */
static enum prefix_type { PREFIX_UNKNOWN, PREFIX_32BIT, PREFIX_64BIT } prefix_type;

static const WCHAR wow6432node[] = {'W','o','w','6','4','3','2','N','o','d','e'};
static const WCHAR symlink_value[] = {'S','y','m','b','o','l','i','c','L','i','n','k','V','a','l','u','e'};
static const struct unicode_str symlink_str = { symlink_value, sizeof(symlink_value) };

static void set_periodic_save_timer(void);
static struct key_value *find_value( const struct key *key, struct unicode_str name, int *index );

/* information about where to save a registry branch */
struct save_branch_info
{
    struct key  *key;
    const char  *filename;
};

#define MAX_SAVE_BRANCH_INFO 3
static int save_branch_count;
static struct save_branch_info save_branch_info[MAX_SAVE_BRANCH_INFO];

unsigned int supported_machines_count = 0;
unsigned short supported_machines[8];
unsigned short native_machine = 0;

#define REGISTRY_READ_CHUNK 65536
#define MAX_LOAD_PATH_CACHE 32

/* information about a file being loaded */
struct file_load_info
{
    const char *filename; /* input file name */
    FILE       *file;     /* input file */
    char       *buffer;   /* line buffer */
    int         len;      /* buffer length */
    int         line;     /* current input line */
    WCHAR      *tmp;      /* temp buffer to use while parsing input */
    size_t      tmplen;   /* length of temp buffer */
    char       *readbuf;  /* buffered file reader chunk */
    int         readpos;  /* current offset in readbuf */
    int         readlen;  /* valid bytes in readbuf */
    int         linelen;  /* length of the current line in buffer */
    struct key *path_cache[MAX_LOAD_PATH_CACHE]; /* last loaded key path chain, relative to base */
    int         cache_depth;                     /* number of valid path_cache entries */
};


struct key_init_data
{
    unsigned int options;
    data_size_t  classlen;
    const WCHAR *class;
    timeout_t    modif;
};

static void key_dump( struct object *obj, int verbose );
static bool key_init( struct object *obj, const void *init_data );
static unsigned int key_map_access( struct object *obj, unsigned int access );
static struct security_descriptor *key_get_sd( struct object *obj );
static WCHAR *key_get_full_name( struct object *obj, data_size_t max, data_size_t *len );
static struct object *key_lookup_name( struct object *obj, struct unicode_str *name,
                                       unsigned int attr, struct object *root );
static int key_link_name( struct object *obj, struct object_name *name, struct object *parent );
static void key_unlink_name( struct object *obj, struct object_name *name );
static int key_close_handle( struct object *obj, struct process *process, obj_handle_t handle );
static void key_destroy( struct object *obj );

static const struct object_ops key_ops =
{
    .size          = sizeof(struct key),
    .type          = &key_type,
    .dump          = key_dump,
    .init          = key_init,
    .map_access    = key_map_access,
    .get_sd        = key_get_sd,
    .get_full_name = key_get_full_name,
    .lookup_name   = key_lookup_name,
    .link_name     = key_link_name,
    .unlink_name   = key_unlink_name,
    .close_handle  = key_close_handle,
    .destroy       = key_destroy,
};


static inline int is_wow6432node( const WCHAR *name, unsigned int len )
{
    len = get_path_element( name, len );
    return (len == sizeof(wow6432node) && !memicmp_strW( name, wow6432node, sizeof( wow6432node )));
}

static inline struct key *get_parent( const struct key *key )
{
    struct object *parent = key->obj.name->parent;

    if (!parent || parent->ops != &key_ops) return NULL;
    return (struct key *)parent;
}

/*
 * The registry text file format v2 used by this code is similar to the one
 * used by REGEDIT import/export functionality, with the following differences:
 * - strings and key names can contain \x escapes for Unicode
 * - key names use escapes too in order to support Unicode
 * - the modification time optionally follows the key name
 * - REG_EXPAND_SZ and REG_MULTI_SZ are saved as strings instead of hex
 */

/* dump the full path of a key */
static void dump_path( const struct key *key, const struct key *base, FILE *f )
{
    if (get_parent( key ) && get_parent( key ) != base)
    {
        dump_path( get_parent( key ), base, f );
        fprintf( f, "\\\\" );
    }
    dump_strW( key->obj.name->name, key->obj.name->len, f, "[]" );
}

/* dump a value to a text file */
static void dump_value( const struct key_value *value, FILE *f )
{
    unsigned int i, dw;
    int count;

    if (value->namelen)
    {
        fputc( '\"', f );
        count = 1 + dump_strW( value->name, value->namelen, f, "\"\"" );
        count += fprintf( f, "\"=" );
    }
    else count = fprintf( f, "@=" );

    switch(value->type)
    {
    case REG_SZ:
    case REG_EXPAND_SZ:
    case REG_MULTI_SZ:
        /* only output properly terminated strings in string format */
        if (value->len < sizeof(WCHAR)) break;
        if (value->len % sizeof(WCHAR)) break;
        if (((WCHAR *)value->data)[value->len / sizeof(WCHAR) - 1]) break;
        if (value->type != REG_SZ) fprintf( f, "str(%x):", value->type );
        fputc( '\"', f );
        dump_strW( (WCHAR *)value->data, value->len - sizeof(WCHAR), f, "\"\"" );
        fprintf( f, "\"\n" );
        return;

    case REG_DWORD:
        if (value->len != sizeof(dw)) break;
        memcpy( &dw, value->data, sizeof(dw) );
        fprintf( f, "dword:%08x\n", dw );
        return;
    }

    if (value->type == REG_BINARY) count += fprintf( f, "hex:" );
    else count += fprintf( f, "hex(%x):", value->type );
    for (i = 0; i < value->len; i++)
    {
        count += fprintf( f, "%02x", *((unsigned char *)value->data + i) );
        if (i < value->len-1)
        {
            fputc( ',', f );
            if (++count > 76)
            {
                fprintf( f, "\\\n  " );
                count = 2;
            }
        }
    }
    fputc( '\n', f );
}

/* find the named child of a given key and return its index */
static struct key *find_subkey( const struct key *key, struct unicode_str name, int *index )
{
    int i, min, max, res;
    data_size_t len;

    min = 0;
    max = key->last_subkey;
    while (min <= max)
    {
        i = (min + max) / 2;
        len = min( key->subkeys[i]->obj.name->len, name.len );
        res = memicmp_strW( key->subkeys[i]->obj.name->name, name.str, len );
        if (!res) res = key->subkeys[i]->obj.name->len - name.len;
        if (!res)
        {
            *index = i;
            return key->subkeys[i];
        }
        if (res > 0) max = i - 1;
        else min = i + 1;
    }
    *index = min;  /* this is where we should insert it */
    return NULL;
}

/* try to grow the array of subkeys; return 1 if OK, 0 on error */
static int grow_subkeys( struct key *key )
{
    struct key **new_subkeys;
    int nb_subkeys;

    if (key->nb_subkeys)
    {
        nb_subkeys = key->nb_subkeys + (key->nb_subkeys / 2);  /* grow by 50% */
        if (!(new_subkeys = realloc( key->subkeys, nb_subkeys * sizeof(*new_subkeys) )))
        {
            set_error( STATUS_NO_MEMORY );
            return 0;
        }
    }
    else
    {
        nb_subkeys = MIN_SUBKEYS;
        if (!(new_subkeys = mem_alloc( nb_subkeys * sizeof(*new_subkeys) ))) return 0;
    }
    key->subkeys    = new_subkeys;
    key->nb_subkeys = nb_subkeys;
    return 1;
}

/* save a registry and all its subkeys to a text file */
static void save_subkeys( const struct key *key, const struct key *base, FILE *f )
{
    int i;

    if (key->flags & KEY_VOLATILE) return;
    /* save key if it has either some values or no subkeys, or needs special options */
    /* keys with no values but subkeys are saved implicitly by saving the subkeys */
    if ((key->last_value >= 0) || (key->last_subkey == -1) || key->class || (key->flags & KEY_SYMLINK))
    {
        fprintf( f, "\n[" );
        if (key != base) dump_path( key, base, f );
        fprintf( f, "] %u\n", (unsigned int)((key->modif - ticks_1601_to_1970) / TICKS_PER_SEC) );
        fprintf( f, "#time=%x%08x\n", (unsigned int)(key->modif >> 32), (unsigned int)key->modif );
        if (key->class)
        {
            fprintf( f, "#class=\"" );
            dump_strW( key->class, key->classlen, f, "\"\"" );
            fprintf( f, "\"\n" );
        }
        if (key->flags & KEY_SYMLINK) fputs( "#link\n", f );
        for (i = 0; i <= key->last_value; i++) dump_value( &key->values[i], f );
    }
    for (i = 0; i <= key->last_subkey; i++) save_subkeys( key->subkeys[i], base, f );
}

static void dump_operation( const struct key *key, const struct key_value *value, const char *op )
{
    fprintf( stderr, "%s key ", op );
    if (key) dump_path( key, NULL, stderr );
    else fprintf( stderr, "ERROR" );
    if (value)
    {
        fprintf( stderr, " value ");
        dump_value( value, stderr );
    }
    else fprintf( stderr, "\n" );
}

static void key_dump( struct object *obj, int verbose )
{
    struct key *key = (struct key *)obj;
    assert( obj->ops == &key_ops );
    fprintf( stderr, "Key flags=%x ", key->flags );
    dump_path( key, NULL, stderr );
    fprintf( stderr, "\n" );
}

static bool key_init( struct object *obj, const void *init_data )
{
    struct key *key = (struct key *)obj;
    struct key *parent = get_parent( key );
    const struct key_init_data *data = init_data;

    key->class       = NULL;
    key->flags       = 0;
    key->last_subkey = -1;
    key->nb_subkeys  = 0;
    key->subkeys     = NULL;
    key->wow6432node = NULL;
    key->nb_values   = 0;
    key->last_value  = -1;
    key->values      = NULL;
    key->modif       = data->modif;
    key->key_id      = key->obj.name ? compute_key_id( parent, key->obj.name->name, key->obj.name->len ) : 0;
    key->val_bloom   = 0;
    key->subkey_bloom = 0;
    key->bloom_valid = false;
    list_init( &key->notify_list );

    if ((key->classlen = (data->classlen / sizeof(WCHAR)) * sizeof(WCHAR)) &&
        !(key->class = memdup( data->class, key->classlen ))) return false;

    if (data->options & REG_OPTION_CREATE_LINK) key->flags |= KEY_SYMLINK;
    if (data->options & REG_OPTION_VOLATILE) key->flags |= KEY_VOLATILE;
    else if (parent && parent->flags & KEY_VOLATILE)
    {
        set_error( STATUS_CHILD_MUST_BE_VOLATILE );
        return false;
    }
    else key->flags |= KEY_DIRTY;

    return true;
}

/* notify waiter and maybe delete the notification */
static void do_notification( struct key *key, struct notify *notify, int del )
{
    unsigned int i;

    for (i = 0; i < notify->event_count; ++i)
    {
        set_event( notify->events[i] );
        release_object( notify->events[i] );
    }
    free( notify->events );
    notify->events = NULL;
    notify->event_count = 0;

    if (del)
    {
        list_remove( &notify->entry );
        free( notify );
    }
}

static inline struct notify *find_notify( struct key *key, struct process *process, obj_handle_t hkey )
{
    struct notify *notify;

    LIST_FOR_EACH_ENTRY( notify, &key->notify_list, struct notify, entry )
    {
        if (notify->process == process && notify->hkey == hkey) return notify;
    }
    return NULL;
}

static unsigned int key_map_access( struct object *obj, unsigned int access )
{
    access = default_map_access( obj, access );
    /* filter the WOW64 masks, as they aren't real access bits */
    return access & ~(KEY_WOW64_64KEY | KEY_WOW64_32KEY);
}

static struct security_descriptor *key_get_sd( struct object *obj )
{
    static struct security_descriptor *key_default_sd;

    if (obj->sd) return obj->sd;

    if (!key_default_sd)
    {
        struct acl *dacl;
        struct ace *ace;
        struct sid *sid;
        size_t users_sid_len = sid_len( &builtin_users_sid );
        size_t admins_sid_len = sid_len( &builtin_admins_sid );
        size_t dacl_len = sizeof(*dacl) + 2 * sizeof(*ace) + users_sid_len + admins_sid_len;

        key_default_sd = mem_alloc( sizeof(*key_default_sd) + 2 * admins_sid_len + dacl_len );
        key_default_sd->control   = SE_DACL_PRESENT;
        key_default_sd->owner_len = admins_sid_len;
        key_default_sd->group_len = admins_sid_len;
        key_default_sd->sacl_len  = 0;
        key_default_sd->dacl_len  = dacl_len;
        sid = (struct sid *)(key_default_sd + 1);
        sid = copy_sid( sid, &builtin_admins_sid );
        copy_sid( sid, &builtin_admins_sid );

        dacl = (struct acl *)((char *)(key_default_sd + 1) + 2 * admins_sid_len);
        dacl->revision = ACL_REVISION;
        dacl->pad1     = 0;
        dacl->size     = dacl_len;
        dacl->count    = 2;
        dacl->pad2     = 0;
        ace = set_ace( ace_first( dacl ), &builtin_users_sid, ACCESS_ALLOWED_ACE_TYPE,
                       INHERIT_ONLY_ACE | CONTAINER_INHERIT_ACE, GENERIC_READ );
        set_ace( ace_next( ace ), &builtin_admins_sid, ACCESS_ALLOWED_ACE_TYPE, 0, KEY_ALL_ACCESS );
    }
    return key_default_sd;
}

static WCHAR *key_get_full_name( struct object *obj, data_size_t max, data_size_t *ret_len )
{
    struct key *key = (struct key *) obj;

    if (key->flags & KEY_DELETED)
    {
        set_error( STATUS_KEY_DELETED );
        return NULL;
    }
    return default_get_full_name( obj, max, ret_len );
}

static struct object *key_lookup_name( struct object *obj, struct unicode_str *name,
                                       unsigned int attr, struct object *root )
{
    struct key *found, *key = (struct key *)obj;
    struct unicode_str tmp;
    data_size_t next;
    int index;

    assert( obj->ops == &key_ops );

    if (!name) return NULL;  /* open the key itself */

    if (key->flags & KEY_DELETED)
    {
        set_error( STATUS_KEY_DELETED );
        return NULL;
    }

    if (key->flags & KEY_SYMLINK)
    {
        struct unicode_str name_left;
        struct key_value *value;

        if (!name->len && (attr & OBJ_OPENLINK)) return NULL;

        if (!(value = find_value( key, symlink_str, &index )) ||
            value->len < sizeof(WCHAR) || *(WCHAR *)value->data != '\\')
        {
            set_error( STATUS_OBJECT_NAME_NOT_FOUND );
            return NULL;
        }
        tmp.str = value->data;
        tmp.len = (value->len / sizeof(WCHAR)) * sizeof(WCHAR);
        if ((obj = lookup_named_object( NULL, tmp, OBJ_CASE_INSENSITIVE, &name_left )))
        {
            if (!name->len) *name = name_left;  /* symlink destination can be created if missing */
            else if (name_left.len)  /* symlink must have been resolved completely */
            {
                release_object( obj );
                obj = NULL;
                set_error( STATUS_OBJECT_NAME_NOT_FOUND );
            }
        }

        key = (struct key *)obj;
        if (key && (key->flags & KEY_WOWSHARE) && (attr & OBJ_KEY_WOW64) && !name->str)
        {
            key = get_parent( key );
            release_object( obj );
            return grab_object( key );
        }

        return obj;
    }

    if (!name->str) return NULL;

    tmp.str = name->str;
    tmp.len = get_path_element( name->str, name->len );

    if (tmp.len > MAX_NAME_LEN * sizeof(WCHAR))
    {
        set_error( STATUS_INVALID_PARAMETER );
        return 0;
    }

    /* skip trailing backslashes */
    for (next = tmp.len; next < name->len; next += sizeof(WCHAR))
        if (name->str[next / sizeof(WCHAR)] != '\\') break;

    if (!(found = find_subkey( key, tmp, &index )))
    {
        if ((key->flags & KEY_WOWSHARE) && (attr & OBJ_KEY_WOW64))
        {
            /* try in the 64-bit parent */
            key = get_parent( key );
            if (!(found = find_subkey( key, tmp, &index ))) return grab_object( key );
        }
    }

    if (!found)
    {
        if (next < name->len)  /* path still has elements */
            set_error( STATUS_OBJECT_NAME_NOT_FOUND );
        else  /* only trailing backslashes */
            name->len = tmp.len;
        return NULL;
    }

    if (next < name->len)  /* move to the next element */
    {
        name->str += next / sizeof(WCHAR);
        name->len -= next;
        if ((attr & OBJ_KEY_WOW64) && found->wow6432node && !is_wow6432node( name->str, name->len ))
            found = found->wow6432node;
    }
    else
    {
        name->str = NULL;
        name->len = 0;
    }
    return grab_object( found );
}

static int key_link_name( struct object *obj, struct object_name *name, struct object *parent )
{
    struct key *key = (struct key *)obj;
    struct key *parent_key = (struct key *)parent;
    struct unicode_str tmp;
    int i, index;

    if (parent->ops != &key_ops)
    {
        /* only the root key can be created inside a normal directory */
        if (!root_key) return directory_link_name( obj, name, parent );
        set_error( STATUS_OBJECT_NAME_NOT_FOUND );
        return 0;
    }

    if (parent_key->last_subkey + 1 == parent_key->nb_subkeys)
    {
        /* need to grow the array */
        if (!grow_subkeys( parent_key )) return 0;
    }
    tmp.str = name->name;
    tmp.len = name->len;
    find_subkey( parent_key, tmp, &index );

    for (i = ++parent_key->last_subkey; i > index; i--)
        parent_key->subkeys[i] = parent_key->subkeys[i - 1];
    parent_key->subkeys[index] = (struct key *)grab_object( key );
    parent_key->bloom_valid = false;
    if (is_wow6432node( name->name, name->len ) &&
        !is_wow6432node( parent_key->obj.name->name, parent_key->obj.name->len ))
        parent_key->wow6432node = key;
    name->parent = parent;
    return 1;
}

static void key_unlink_name( struct object *obj, struct object_name *name )
{
    struct key *key = (struct key *)obj;
    struct key *parent = (struct key *)name->parent;
    int i, nb_subkeys;

    if (!parent) return;

    if (parent->obj.ops != &key_ops)
    {
        unlink_name( name );
        return;
    }

    for (i = 0; i <= parent->last_subkey; i++) if (parent->subkeys[i] == key) break;
    assert( i <= parent->last_subkey );
    for ( ; i < parent->last_subkey; i++) parent->subkeys[i] = parent->subkeys[i + 1];
    parent->last_subkey--;
    parent->bloom_valid = false;
    name->parent = NULL;
    if (parent->wow6432node == key) parent->wow6432node = NULL;
    release_object( key );

    /* try to shrink the array */
    nb_subkeys = parent->nb_subkeys;
    if (nb_subkeys > MIN_SUBKEYS && parent->last_subkey < nb_subkeys / 2)
    {
        struct key **new_subkeys;
        nb_subkeys -= nb_subkeys / 3;  /* shrink by 33% */
        if (nb_subkeys < MIN_SUBKEYS) nb_subkeys = MIN_SUBKEYS;
        if (!(new_subkeys = realloc( parent->subkeys, nb_subkeys * sizeof(*new_subkeys) ))) return;
        parent->subkeys = new_subkeys;
        parent->nb_subkeys = nb_subkeys;
    }
}

/* close the notification associated with a handle */
static int key_close_handle( struct object *obj, struct process *process, obj_handle_t handle )
{
    struct key * key = (struct key *) obj;
    struct notify *notify = find_notify( key, process, handle );
    if (notify) do_notification( key, notify, 1 );
    reg_shm_clear_handle( process->id, handle );
    return 1;  /* ok to close */
}

static void key_destroy( struct object *obj )
{
    int i;
    struct list *ptr;
    struct key *key = (struct key *)obj;
    assert( obj->ops == &key_ops );

    free( key->class );
    for (i = 0; i <= key->last_value; i++)
    {
        free( key->values[i].name );
        free( key->values[i].data );
    }
    free( key->values );
    for (i = 0; i <= key->last_subkey; i++)
    {
        key->subkeys[i]->obj.name->parent = NULL;
        release_object( key->subkeys[i] );
    }
    free( key->subkeys );
    /* unconditionally notify everything waiting on this key */
    while ((ptr = list_head( &key->notify_list )))
    {
        struct notify *notify = LIST_ENTRY( ptr, struct notify, entry );
        do_notification( key, notify, 1 );
    }
}

/* mark a key and all its parents as dirty (modified) */
static void make_dirty( struct key *key )
{
    while (key)
    {
        if (key->flags & (KEY_DIRTY|KEY_VOLATILE)) return;  /* nothing to do */
        key->flags |= KEY_DIRTY;
        key = get_parent( key );
    }
}

/* mark a key and all its subkeys as clean (not modified) */
static void make_clean( struct key *key )
{
    int i;

    if (key->flags & KEY_VOLATILE) return;
    if (!(key->flags & KEY_DIRTY)) return;
    key->flags &= ~KEY_DIRTY;
    for (i = 0; i <= key->last_subkey; i++) make_clean( key->subkeys[i] );
}

/* go through all the notifications and send them if necessary */
static void check_notify( struct key *key, unsigned int change, int not_subtree )
{
    struct list *ptr, *next;

    LIST_FOR_EACH_SAFE( ptr, next, &key->notify_list )
    {
        struct notify *n = LIST_ENTRY( ptr, struct notify, entry );
        if ( ( not_subtree || n->subtree ) && ( change & n->filter ) )
            do_notification( key, n, 0 );
    }
}

/* update key modification time */
static void touch_key( struct key *key, unsigned int change )
{
    key->modif = current_time;
    make_dirty( key );

    /* do notifications */
    check_notify( key, change, 1 );
    for (key = get_parent( key ); key; key = get_parent( key )) check_notify( key, change, 0 );
}

/* get the wow6432node key if any, grabbing it and releasing the original key */
static struct key *grab_wow6432node( struct key *key )
{
    struct key *ret = key->wow6432node;

    if (!ret) return key;
    if (ret->flags & KEY_WOWSHARE) return key;
    grab_object( ret );
    release_object( key );
    return ret;
}

/* recursively obtain the wow6432node parent key if any */
static struct key *get_wow6432node( struct key *key )
{
    struct key *parent, *ret;
    struct unicode_str name;
    int index;

    if (!key)
        return NULL;

    if (key->wow6432node)
        return key->wow6432node;

    parent = get_parent( key );
    if (parent && key == parent->wow6432node)
        return key;

    if (!(ret = get_wow6432node( parent )))
        return key;

    name.str = key->obj.name->name;
    name.len = key->obj.name->len;
    return find_subkey( ret, name, &index );
}

/* get the real parent key, taking wow6432node into account */
static struct object *get_wow6432_parent( struct key *parent, unsigned int access, struct unicode_str name )
{
    if (parent && !(access & KEY_WOW64_64KEY) && !is_wow6432node( name.str, name.len ))
    {
        struct key *key = get_wow6432node( parent );
        if (key && ((access & KEY_WOW64_32KEY) || (key->flags & KEY_WOWSHARE))) return &key->obj;
    }
    return &parent->obj;
}

/* recursively create a subkey (for internal use only) */
static struct key *create_key_recursive( struct key *root, struct unicode_str name, timeout_t modif )
{
    struct key *key, *parent = (struct key *)grab_object( root );
    struct key_init_data data = { .modif = modif };
    struct object_params params = { .ops = &key_ops, .name = name, .attr = OBJ_OPENIF, .init_data = &data };
    data_size_t len = name.len;

    while (len)
    {
        params.name.len = get_path_element( params.name.str, len );
        params.root = &parent->obj;
        key = create_named_object( &params );
        release_object( parent );
        if (!key) return NULL;
        parent = key;

        /* skip trailing \\ and move to the next element */
        if (params.name.len < len)
        {
            params.name.len += sizeof(WCHAR);
            params.name.str += params.name.len / sizeof(WCHAR);
            len -= params.name.len;
        }
        else break;
    }
    return parent;
}

static void reg_shm_recompute_blooms( struct key *key )
{
    uint64_t vbloom = 0, sbloom = 0;
    int i;

    if (key->last_value < 32)
        for (i = 0; i <= key->last_value; i++)
            vbloom |= reg_shm_bloom_mask( key->values[i].name, key->values[i].namelen );
    if (key->last_subkey < 32)
        for (i = 0; i <= key->last_subkey; i++)
        {
            if (key->subkeys[i]->obj.name)
                sbloom |= reg_shm_bloom_mask( key->subkeys[i]->obj.name->name, key->subkeys[i]->obj.name->len );
            else
                sbloom = ~0ULL;
        }
    key->val_bloom = vbloom;
    key->subkey_bloom = sbloom;
    key->bloom_valid = true;
}

static uint32_t reg_shm_sync_key( struct key *key )
{
    struct reg_shm_key_slot *slot;
    uint64_t vbloom, sbloom;
    uint32_t val_epoch;

    if (!reg_shm || !key || !key->key_id || (key->flags & (KEY_DELETED | KEY_PREDEF))) return 0;
    slot = reg_shm_get_key_slot( key->key_id );
    if (!slot) return 0;

    if ((key->last_value >= 0 && key->last_value < 32) ||
        (key->last_subkey >= 0 && key->last_subkey < 32))
    {
        if (!key->bloom_valid) reg_shm_recompute_blooms( key );
    }

    if (key->last_value < 0) vbloom = 0;
    else if (key->last_value < 32) vbloom = key->val_bloom;
    else vbloom = ~0ULL;

    if ((key->flags & (KEY_SYMLINK | KEY_WOWSHARE | KEY_PREDEF)) || key->wow6432node || key->last_subkey >= 32)
        sbloom = ~0ULL;
    else if (key->last_subkey < 0) sbloom = 0;
    else sbloom = key->subkey_bloom;

    reg_shm_write_begin( &slot->seq );
    slot->val_bloom = vbloom;
    slot->subkey_bloom = sbloom;
    val_epoch = slot->val_epoch;
    reg_shm_write_end( &slot->seq );
    return val_epoch;
}

static void reg_shm_prepopulate_vals( const struct key *key, uint32_t key_val_epoch )
{
    int i;

    if (!reg_shm || !key || !key->key_id || !key_val_epoch || (key->flags & (KEY_DELETED | KEY_PREDEF))) return;
    if (key->last_value < 0 || key->last_value >= 16) return;
    for (i = 0; i <= key->last_value; i++)
    {
        const struct key_value *v = &key->values[i];
        if (v->namelen <= REG_SHM_VAL_MAX_NAME && v->len <= REG_SHM_VAL_MAX_DATA)
            reg_shm_put_val( key->key_id, key_val_epoch, STATUS_SUCCESS, v->type, v->name, v->namelen, v->data, v->len );
    }
}

/* publish an enumeration snapshot (values + subkeys) of a key into shared memory */
static void reg_shm_fill_enum( struct key *key )
{
    struct reg_shm_enum_slot *slot;
    uint32_t bucket, i, target, flags = 0;
    uint64_t h;

    if (!reg_shm || !key->key_id) return;
    h = key->key_id * 0x9e3779b97f4a7c15ULL;
    bucket = (uint32_t)(h & (REG_SHM_ENUM_BUCKETS - 1)) * REG_SHM_ENUM_WAYS;

    target = bucket + (reg_shm->rr_enum++ & (REG_SHM_ENUM_WAYS - 1));
    for (i = 0; i < REG_SHM_ENUM_WAYS; i++)
    {
        slot = &reg_shm->enum_table[bucket + i];
        if (slot->key_id == key->key_id || !slot->key_id)
        {
            target = bucket + i;
            break;
        }
    }
    slot = &reg_shm->enum_table[target];

    reg_shm_write_begin( &slot->seq );
    slot->key_id = key->key_id;
    reg_shm_get_key_epochs( key->key_id, &slot->val_epoch, &slot->tree_epoch );
    slot->modif = key->modif;
    slot->val_count = key->last_value + 1;
    slot->subkey_count = key->last_subkey + 1;
    slot->max_subkey = slot->max_class = slot->max_value = slot->max_data = 0;
    for (i = 0; i < slot->subkey_count; i++)
    {
        if (key->subkeys[i]->obj.name->len > slot->max_subkey) slot->max_subkey = key->subkeys[i]->obj.name->len;
        if (key->subkeys[i]->classlen > slot->max_class) slot->max_class = key->subkeys[i]->classlen;
    }
    for (i = 0; i < slot->val_count; i++)
    {
        if (key->values[i].namelen > slot->max_value) slot->max_value = key->values[i].namelen;
        if (key->values[i].len > slot->max_data) slot->max_data = key->values[i].len;
    }
    slot->self_name_len = key->obj.name ? key->obj.name->len : 0;
    slot->self_class_len = key->classlen;
    if (slot->self_name_len <= REG_SHM_ENUM_MAX_NAME && slot->self_class_len <= REG_SHM_ENUM_MAX_CLASS)
    {
        flags |= REG_SHM_ENUM_FLAG_SELF;
        if (slot->self_name_len) memcpy( slot->self_name, key->obj.name->name, slot->self_name_len );
        if (slot->self_class_len) memcpy( slot->self_class, key->class, slot->self_class_len );
    }
    if (slot->val_count <= REG_SHM_ENUM_MAX_VALS)
    {
        flags |= REG_SHM_ENUM_FLAG_VALS;
        for (i = 0; i < slot->val_count; i++)
        {
            slot->vals[i].type = key->values[i].type;
            slot->vals[i].name_len = key->values[i].namelen;
            slot->vals[i].data_len = key->values[i].len;
            slot->vals[i].pad = 0;
            if (key->values[i].namelen)
                memcpy( slot->vals[i].name, key->values[i].name, min( key->values[i].namelen, REG_SHM_ENUM_MAX_NAME ) );
            if (key->values[i].data && key->values[i].len)
                memcpy( slot->vals[i].data, key->values[i].data, min( key->values[i].len, REG_SHM_ENUM_MAX_DATA ) );
        }
    }
    if (slot->subkey_count <= REG_SHM_ENUM_MAX_SUBKEYS)
    {
        for (i = 0; i < slot->subkey_count; i++)
            if (key->subkeys[i]->obj.name->len > REG_SHM_ENUM_MAX_NAME ||
                key->subkeys[i]->classlen > REG_SHM_ENUM_MAX_CLASS) break;
        if (i == slot->subkey_count)
        {
            flags |= REG_SHM_ENUM_FLAG_SUBKEYS;
            for (i = 0; i < slot->subkey_count; i++)
            {
                slot->subkeys[i].modif = key->subkeys[i]->modif;
                slot->subkeys[i].name_len = key->subkeys[i]->obj.name->len;
                slot->subkeys[i].class_len = key->subkeys[i]->classlen;
                memcpy( slot->subkeys[i].name, key->subkeys[i]->obj.name->name, slot->subkeys[i].name_len );
                if (slot->subkeys[i].class_len) memcpy( slot->subkeys[i].class, key->subkeys[i]->class, slot->subkeys[i].class_len );
            }
        }
    }
    slot->flags = flags;
    reg_shm_write_end( &slot->seq );
}

/* query information about a key or a subkey */
static void enum_key( struct key *key, int index, int info_class, struct enum_key_reply *reply )
{
    int i;
    data_size_t len, namelen, classlen;
    data_size_t max_subkey = 0, max_class = 0;
    data_size_t max_value = 0, max_data = 0;
    WCHAR *fullname = NULL;
    char *data;

    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return;
    }

    if (index != -1)  /* -1 means use the specified key directly */
    {
        if ((index < 0) || (index > key->last_subkey))
        {
            set_error( STATUS_NO_MORE_ENTRIES );
            return;
        }
        key = key->subkeys[index];
    }

    namelen = key->obj.name->len;
    classlen = key->classlen;

    switch(info_class)
    {
    case KeyNameInformation:
        if (!(fullname = key_get_full_name( &key->obj, ~0u, &namelen ))) return;
        /* fall through */
    case KeyBasicInformation:
        classlen = 0; /* only return the name */
        /* fall through */
    case KeyNodeInformation:
        reply->max_subkey = 0;
        reply->max_class  = 0;
        reply->max_value  = 0;
        reply->max_data   = 0;
        break;
    case KeyFullInformation:
    case KeyCachedInformation:
        for (i = 0; i <= key->last_subkey; i++)
        {
            if (key->subkeys[i]->obj.name->len > max_subkey) max_subkey = key->subkeys[i]->obj.name->len;
            if (key->subkeys[i]->classlen > max_class) max_class = key->subkeys[i]->classlen;
        }
        for (i = 0; i <= key->last_value; i++)
        {
            if (key->values[i].namelen > max_value) max_value = key->values[i].namelen;
            if (key->values[i].len > max_data) max_data = key->values[i].len;
        }
        reply->max_subkey = max_subkey;
        reply->max_class  = max_class;
        reply->max_value  = max_value;
        reply->max_data   = max_data;
        reply->namelen    = namelen;
        if (info_class == KeyCachedInformation)
            classlen = 0; /* don't return any data, only its size */
        namelen = 0;  /* don't return name */
        break;
    default:
        set_error( STATUS_INVALID_PARAMETER );
        return;
    }
    reply->subkeys = key->last_subkey + 1;
    reply->values  = key->last_value + 1;
    reply->modif   = key->modif;
    reply->total   = namelen + classlen;

    len = min( reply->total, get_reply_max_size() );
    if (len && (data = set_reply_data_size( len )))
    {
        if (len > namelen)
        {
            reply->namelen = namelen;
            data = mem_append( data, key->obj.name->name, namelen );
            memcpy( data, key->class, len - namelen );
        }
        else if (info_class == KeyNameInformation)
        {
            reply->namelen = namelen;
            memcpy( data, fullname, len );
        }
        else
        {
            reply->namelen = len;
            memcpy( data, key->obj.name->name, len );
        }
    }
    free( fullname );
    if (debug_level > 1) dump_operation( key, NULL, "Enum" );
}

/* rename a key and its values */
static void rename_key( struct key *key, struct unicode_str new_name )
{
    struct object_name *new_name_ptr;
    struct key *parent = get_parent( key );
    data_size_t len;
    int i, index, cur_index;

    /* changing to a path is not allowed */
    len = get_path_element( new_name.str, new_name.len );
    if (!len || len != new_name.len || len > MAX_NAME_LEN * sizeof(WCHAR))
    {
        set_error( STATUS_INVALID_PARAMETER );
        return;
    }

    /* check for existing subkey with the same name */
    if (!parent || find_subkey( parent, new_name, &index ))
    {
        set_error( STATUS_CANNOT_DELETE );
        return;
    }

    if (key == parent->wow6432node || is_wow6432node( new_name.str, new_name.len ))
    {
        set_error( STATUS_INVALID_PARAMETER );
        return;
    }

    if (!(new_name_ptr = mem_alloc( offsetof( struct object_name, name[new_name.len / sizeof(WCHAR)] ))))
        return;

    new_name_ptr->obj = &key->obj;
    new_name_ptr->len = new_name.len;
    new_name_ptr->parent = &parent->obj;
    memcpy( new_name_ptr->name, new_name.str, new_name.len );

    for (cur_index = 0; cur_index <= parent->last_subkey; cur_index++)
        if (parent->subkeys[cur_index] == key) break;

    if (cur_index < index)
    {
        --index;
        for (i = cur_index; i < index; ++i) parent->subkeys[i] = parent->subkeys[i+1];
    }
    else if (cur_index > index)
    {
        for (i = cur_index; i > index; --i) parent->subkeys[i] = parent->subkeys[i-1];
    }
    parent->subkeys[index] = key;

    free( key->obj.name );
    key->obj.name = new_name_ptr;

    if (debug_level > 1) dump_operation( key, NULL, "Rename" );
    touch_key( key, REG_NOTIFY_CHANGE_NAME );
    if (parent)
    {
        parent->bloom_valid = false;
        reg_shm_touch_tree( parent->key_id );
        reg_shm_sync_key( parent );
    }
}

/* delete a key and its values */
static int delete_key( struct key *key, int recurse )
{
    struct key *parent;

    if (key->flags & KEY_DELETED) return 1;

    if (!(parent = get_parent( key )))
    {
        set_error( STATUS_ACCESS_DENIED );
        return 0;
    }
    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return 0;
    }

    if (recurse)
    {
        while (key->last_subkey >= 0)
            if (!delete_key( key->subkeys[key->last_subkey], 1 )) return 0;
    }
    else if (key->last_subkey >= 0)  /* we can only delete a key that has no subkeys */
    {
        set_error( STATUS_ACCESS_DENIED );
        return 0;
    }

    if (debug_level > 1) dump_operation( key, NULL, "Delete" );
    key->flags |= KEY_DELETED;
    unlink_named_object( &key->obj );
    touch_key( parent, REG_NOTIFY_CHANGE_NAME );
    reg_shm_touch_tree( parent->key_id );
    reg_shm_touch_tree( key->key_id );
    reg_shm_touch_val( key->key_id );
    return 1;
}

/* try to grow the array of values; return 1 if OK, 0 on error */
static int grow_values( struct key *key )
{
    struct key_value *new_val;
    int nb_values;

    if (key->nb_values)
    {
        nb_values = key->nb_values + (key->nb_values / 2);  /* grow by 50% */
        if (!(new_val = realloc( key->values, nb_values * sizeof(*new_val) )))
        {
            set_error( STATUS_NO_MEMORY );
            return 0;
        }
    }
    else
    {
        nb_values = MIN_VALUES;
        if (!(new_val = mem_alloc( nb_values * sizeof(*new_val) ))) return 0;
    }
    key->values = new_val;
    key->nb_values = nb_values;
    return 1;
}

/* find the named value of a given key and return its index in the array */
static struct key_value *find_value( const struct key *key, struct unicode_str name, int *index )
{
    int i, min, max, res;
    data_size_t len;

    min = 0;
    max = key->last_value;
    while (min <= max)
    {
        i = (min + max) / 2;
        len = min( key->values[i].namelen, name.len );
        res = memicmp_strW( key->values[i].name, name.str, len );
        if (!res) res = key->values[i].namelen - name.len;
        if (!res)
        {
            *index = i;
            return &key->values[i];
        }
        if (res > 0) max = i - 1;
        else min = i + 1;
    }
    *index = min;  /* this is where we should insert it */
    return NULL;
}

/* insert a new value; the index must have been returned by find_value */
static struct key_value *insert_value( struct key *key, struct unicode_str name, int index )
{
    struct key_value *value;
    WCHAR *new_name = NULL;
    int i;

    if (name.len > MAX_VALUE_LEN * sizeof(WCHAR))
    {
        set_error( STATUS_NAME_TOO_LONG );
        return NULL;
    }
    if (key->last_value + 1 == key->nb_values)
    {
        if (!grow_values( key )) return NULL;
    }
    if (name.len && !(new_name = memdup( name.str, name.len ))) return NULL;
    for (i = ++key->last_value; i > index; i--) key->values[i] = key->values[i - 1];
    value = &key->values[index];
    value->name    = new_name;
    value->namelen = name.len;
    value->len     = 0;
    value->data    = NULL;
    key->bloom_valid = false;
    return value;
}

/* set a key value */
static void set_value( struct key *key, struct unicode_str name,
                       int type, const void *data, data_size_t len )
{
    struct key_value *value;
    void *ptr = NULL;
    int index;

    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return;
    }

    if ((value = find_value( key, name, &index )))
    {
        /* check if the new value is identical to the existing one */
        if (value->type == type && value->len == len &&
            value->data && !memcmp( value->data, data, len ))
        {
            if (debug_level > 1) dump_operation( key, value, "Skip setting" );
            return;
        }
    }

    if (key->flags & KEY_SYMLINK)
    {
        if (type != REG_LINK || name.len != symlink_str.len ||
            memicmp_strW( name.str, symlink_str.str, name.len ))
        {
            set_error( STATUS_ACCESS_DENIED );
            return;
        }
    }

    if (len && !(ptr = memdup( data, len ))) return;

    if (!value)
    {
        if (!(value = insert_value( key, name, index )))
        {
            free( ptr );
            return;
        }
    }
    else free( value->data ); /* already existing, free previous data */

    value->type  = type;
    value->len   = len;
    value->data  = ptr;
    touch_key( key, REG_NOTIFY_CHANGE_LAST_SET );
    reg_shm_touch_val( key->key_id );
    {
        uint32_t kve = reg_shm_sync_key( key );
        if (name.len <= REG_SHM_VAL_MAX_NAME && len <= REG_SHM_VAL_MAX_DATA)
            reg_shm_put_val( key->key_id, kve, STATUS_SUCCESS, type, name.str, name.len, ptr, len );
        else
            reg_shm_invalidate_val( key->key_id, name.str, name.len );
    }
    if (debug_level > 1) dump_operation( key, value, "Set" );
}

/* get a key value */
static void get_value( struct key *key, struct unicode_str name, int *type, data_size_t *len )
{
    struct key_value *value;
    int index;

    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return;
    }

    if ((value = find_value( key, name, &index )))
    {
        uint32_t kve = reg_shm_sync_key( key );
        *type = value->type;
        *len  = value->len;
        if (value->data) set_reply_data( value->data, min( value->len, get_reply_max_size() ));
        reg_shm_put_val( key->key_id, kve, STATUS_SUCCESS, value->type, name.str, name.len, value->data, value->len );
        if (debug_level > 1) dump_operation( key, value, "Get" );
    }
    else
    {
        uint32_t kve = reg_shm_sync_key( key );
        *type = -1;
        set_error( STATUS_OBJECT_NAME_NOT_FOUND );
        reg_shm_put_val( key->key_id, kve, STATUS_OBJECT_NAME_NOT_FOUND, 0, name.str, name.len, NULL, 0 );
    }
}

/* enumerate a key value */
static void enum_value( struct key *key, int i, int info_class, struct enum_key_value_reply *reply )
{
    struct key_value *value;

    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return;
    }

    if (i < 0 || i > key->last_value) set_error( STATUS_NO_MORE_ENTRIES );
    else
    {
        void *data;
        data_size_t namelen, maxlen;

        value = &key->values[i];
        reply->type = value->type;
        namelen = value->namelen;

        switch(info_class)
        {
        case KeyValueBasicInformation:
            reply->total = namelen;
            break;
        case KeyValueFullInformation:
            reply->total = namelen + value->len;
            break;
        case KeyValuePartialInformation:
            reply->total = value->len;
            namelen = 0;
            break;
        default:
            set_error( STATUS_INVALID_PARAMETER );
            return;
        }

        maxlen = min( reply->total, get_reply_max_size() );
        if (maxlen && ((data = set_reply_data_size( maxlen ))))
        {
            if (maxlen > namelen)
            {
                reply->namelen = namelen;
                data = mem_append( data, value->name, namelen );
                memcpy( data, value->data, maxlen - namelen );
            }
            else
            {
                reply->namelen = maxlen;
                memcpy( data, value->name, maxlen );
            }
        }
        if (debug_level > 1) dump_operation( key, value, "Enum" );
    }
}

/* delete a value */
static void delete_value( struct key *key, struct unicode_str name )
{
    struct key_value *value;
    int i, index, nb_values;

    if (key->flags & KEY_PREDEF)
    {
        set_error( STATUS_INVALID_HANDLE );
        return;
    }

    if (!(value = find_value( key, name, &index )))
    {
        set_error( STATUS_OBJECT_NAME_NOT_FOUND );
        return;
    }
    if (debug_level > 1) dump_operation( key, value, "Delete" );
    free( value->name );
    free( value->data );
    for (i = index; i < key->last_value; i++) key->values[i] = key->values[i + 1];
    key->last_value--;
    key->bloom_valid = false;
    touch_key( key, REG_NOTIFY_CHANGE_LAST_SET );
    reg_shm_touch_val( key->key_id );
    {
        uint32_t kve = reg_shm_sync_key( key );
        if (name.len <= REG_SHM_VAL_MAX_NAME)
            reg_shm_put_val( key->key_id, kve, STATUS_OBJECT_NAME_NOT_FOUND, 0, name.str, name.len, NULL, 0 );
        else
            reg_shm_invalidate_val( key->key_id, name.str, name.len );
    }

    /* try to shrink the array */
    nb_values = key->nb_values;
    if (nb_values > MIN_VALUES && key->last_value < nb_values / 2)
    {
        struct key_value *new_val;
        nb_values -= nb_values / 3;  /* shrink by 33% */
        if (nb_values < MIN_VALUES) nb_values = MIN_VALUES;
        if (!(new_val = realloc( key->values, nb_values * sizeof(*new_val) ))) return;
        key->values = new_val;
        key->nb_values = nb_values;
    }
}

/* get the registry key corresponding to an hkey handle */
static struct key *get_hkey_obj( obj_handle_t hkey, unsigned int access )
{
    struct key *key = (struct key *)get_handle_obj( current->process, hkey, access, &key_ops );

    if (key && key->flags & KEY_DELETED)
    {
        set_error( STATUS_KEY_DELETED );
        release_object( key );
        key = NULL;
    }
    return key;
}

/* grow the line buffer so at least need+1 bytes fit */
static int grow_line_buffer( struct file_load_info *info, int need )
{
    char *newbuf;
    int newlen = info->len;

    if (newlen > need) return 1;
    while (newlen <= need) newlen += newlen / 2;
    if (!(newbuf = realloc( info->buffer, newlen )))
    {
        set_error( STATUS_NO_MEMORY );
        return -1;
    }
    info->buffer = newbuf;
    info->len = newlen;
    return 1;
}

/* read a line from the input file */
static int read_next_line( struct file_load_info *info )
{
    int pos = 0;

    info->line++;
    for (;;)
    {
        char *newline;
        int avail, take, n;

        if (info->readpos == info->readlen)
        {
            n = read( fileno(info->file), info->readbuf, REGISTRY_READ_CHUNK );
            if (n <= 0)
            {
                /* EOF */
                if (!pos)
                {
                    info->linelen = 0;
                    return 0;
                }
                info->buffer[pos] = 0;
                info->linelen = pos;
                return 1;
            }
            info->readlen = n;
            info->readpos = 0;
        }
        avail = info->readlen - info->readpos;
        newline = memchr( info->readbuf + info->readpos, '\n', avail );
        take = newline ? (int)(newline - (info->readbuf + info->readpos)) : avail;
        if (grow_line_buffer( info, pos + take + 1 ) < 0) return -1;
        memcpy( info->buffer + pos, info->readbuf + info->readpos, take );
        pos += take;
        info->readpos += take;
        if (newline)
        {
            info->readpos++;  /* consume newline */
            info->buffer[pos] = 0;
            if (pos > 0 && info->buffer[pos-1] == '\r')
            {
                info->buffer[pos-1] = 0;
                pos--;
            }
            info->linelen = pos;
            return 1;
        }
    }
}

/* length of a string pointing inside the current line buffer */
static size_t line_strlen( struct file_load_info *info, const char *str )
{
    size_t off = (uintptr_t)str - (uintptr_t)info->buffer;

    if (off <= (size_t)info->linelen) return info->linelen - off;
    return strlen( str );
}

/* make sure the temp buffer holds enough space */
static int get_file_tmp_space( struct file_load_info *info, size_t size )
{
    WCHAR *tmp;
    if (info->tmplen >= size) return 1;
    if (!(tmp = realloc( info->tmp, size )))
    {
        set_error( STATUS_NO_MEMORY );
        return 0;
    }
    info->tmp = tmp;
    info->tmplen = size;
    return 1;
}

/* report an error while loading an input file */
static void file_read_error( const char *err, struct file_load_info *info )
{
    if (info->filename)
        fprintf( stderr, "%s:%d: %s '%s'\n", info->filename, info->line, err, info->buffer );
    else
        fprintf( stderr, "<fd>:%d: %s '%s'\n", info->line, err, info->buffer );
}

/* convert a data type tag to a value type */
static int get_data_type( const char *buffer, int *type, int *parse_type )
{
    const char *p = buffer;
    char *end;

    if (p[0] == '"')
    {
        *parse_type = REG_SZ;
        *type = REG_SZ;
        return 1;
    }
    if (p[0] == 's' && p[1] == 't' && p[2] == 'r')
    {
        if (p[3] == ':' && p[4] == '"')
        {
            *parse_type = REG_SZ;
            *type = REG_SZ;
            return 5;
        }
        if (p[3] == '(' && p[5] == ')' && p[6] == ':' && p[7] == '"')
        {
            if (p[4] == '2')
            {
                *parse_type = REG_SZ;
                *type = REG_EXPAND_SZ;
                return 8;
            }
            if (p[4] == '7')
            {
                *parse_type = REG_SZ;
                *type = REG_MULTI_SZ;
                return 8;
            }
        }
        return 0;
    }
    if (p[0] == 'h' && p[1] == 'e' && p[2] == 'x')
    {
        if (p[3] == ':')
        {
            *parse_type = REG_BINARY;
            *type = REG_BINARY;
            return 4;
        }
        if (p[3] == '(')
        {
            *parse_type = REG_BINARY;
            /* "hex(xx):" is special */
            *type = (int)strtoul( buffer + 4, &end, 16 );
            if ((end <= buffer) || end[0] != ')' || end[1] != ':') return 0;
            return end + 2 - buffer;
        }
        return 0;
    }
    if (p[0] == 'd' && p[1] == 'w' && p[2] == 'o' && p[3] == 'r' && p[4] == 'd' && p[5] == ':')
    {
        *parse_type = REG_DWORD;
        *type = REG_DWORD;
        return 6;
    }
    return 0;
}

/* release cached key path entries starting at index from */
static void release_path_cache( struct file_load_info *info, int from )
{
    while (info->cache_depth > from)
    {
        info->cache_depth--;
        if (info->path_cache[info->cache_depth])
        {
            release_object( info->path_cache[info->cache_depth] );
            info->path_cache[info->cache_depth] = NULL;
        }
    }
}

/* load and create a key from the input file */
static struct key *load_key( struct key *base, const char *buffer, int prefix_len,
                             struct file_load_info *info, timeout_t *modif )
{
    struct key_init_data data = { .modif = 0 };
    struct object_params params = { .ops = &key_ops, .attr = OBJ_OPENIF, .init_data = &data };
    WCHAR *p;
    struct unicode_str name;
    int res, common, depth;
    unsigned int mod;
    data_size_t len, elem_len, rem;
    struct key *parent, *key;
    const WCHAR *elem_str;

    if (!get_file_tmp_space( info, line_strlen( info, buffer ) * sizeof(WCHAR) )) return NULL;

    len = info->tmplen;
    if ((res = parse_strW( info->tmp, &len, buffer, ']' )) == -1)
    {
        file_read_error( "Malformed key", info );
        return NULL;
    }
    {
        const char *q = buffer + res;
        unsigned long long val = 0;
        int n = 0, ok = 0;

        while (ascii_isspace( *q )) q++;
        while (n < 10 && ascii_isdigit( *q ))
        {
            val = val * 10 + (*q++ - '0');
            n++;
        }
        if (n && !ascii_isdigit( *q ) && val <= 0xffffffffULL)
        {
            mod = (unsigned int)val;
            ok = 1;
        }
        if (!ok && sscanf( buffer + res, " %u", &mod ) != 1) ok = 0;
        else ok = 1;
        if (ok) *modif = (timeout_t)mod * TICKS_PER_SEC + ticks_1601_to_1970;
        else *modif = current_time;
    }

    p = info->tmp;
    while (prefix_len && *p) { if (*p++ == '\\') prefix_len--; }

    if (!*p)
    {
        if (prefix_len > 1)
        {
            file_read_error( "Malformed key", info );
            return NULL;
        }
        release_path_cache( info, 0 );
        /* empty key name, return base key */
        return (struct key *)grab_object( base );
    }
    name.str = p;
    name.len = len - (p - info->tmp + 1) * sizeof(WCHAR);

    /* match the leading path elements against the previously loaded path so
     * existing ancestors are not looked up again from the base key; use the
     * cached element length and verify the delimiter boundary instead of
     * rescanning the current path for every cached element */
    common = 0;
    elem_str = name.str;
    rem = name.len;
    while (rem && common < info->cache_depth && common < MAX_LOAD_PATH_CACHE)
    {
        key = info->path_cache[common];
        if (!key || !key->obj.name) break;
        elem_len = key->obj.name->len;
        if (!elem_len || elem_len > rem) break;
        if (memicmp_strW( key->obj.name->name, elem_str, elem_len )) break;
        if (elem_len == rem)
        {
            common++;
            elem_str += elem_len / sizeof(WCHAR);
            rem = 0;
            break;
        }
        if (elem_str[elem_len / sizeof(WCHAR)] != '\\') break;
        common++;
        elem_str += elem_len / sizeof(WCHAR) + 1;
        rem -= elem_len + sizeof(WCHAR);
    }

    release_path_cache( info, common );
    parent = common ? (struct key *)grab_object( &info->path_cache[common-1]->obj )
                    : (struct key *)grab_object( base );
    depth = common;

    while (rem)
    {
        elem_len = get_path_element( elem_str, rem );
        params.name.str = elem_str;
        params.name.len = elem_len;
        params.root = &parent->obj;
        key = (struct key *)create_named_object( &params );
        release_object( parent );
        if (!key)
        {
            release_path_cache( info, common );
            return NULL;
        }
        parent = key;
        if (depth < MAX_LOAD_PATH_CACHE)
            info->path_cache[depth] = (struct key *)grab_object( key );
        depth++;
        if (elem_len < rem)
        {
            elem_str += elem_len / sizeof(WCHAR) + 1;
            rem -= elem_len + sizeof(WCHAR);
        }
        else break;
    }
    if (depth > MAX_LOAD_PATH_CACHE) depth = MAX_LOAD_PATH_CACHE;
    info->cache_depth = depth;
    return parent;
}

/* update the modification time of a key (and its parents) after it has been loaded from a file */
static void update_key_time( struct key *key, timeout_t modif )
{
    while (key && !key->modif)
    {
        key->modif = modif;
        key = get_parent( key );
    }
}

/* load a global option from the input file */
static int load_global_option( const char *buffer, struct file_load_info *info )
{
    const char *p;

    if (buffer[0] == '#' && buffer[1] == 'a' && buffer[2] == 'r' && buffer[3] == 'c' &&
        buffer[4] == 'h' && buffer[5] == '=')
    {
        enum prefix_type type;
        p = buffer + 6;
        if (p[0] == 'w' && p[1] == 'i' && p[2] == 'n' && p[3] == '3' && p[4] == '2' && !p[5]) type = PREFIX_32BIT;
        else if (p[0] == 'w' && p[1] == 'i' && p[2] == 'n' && p[3] == '6' && p[4] == '4' && !p[5]) type = PREFIX_64BIT;
        else
        {
            file_read_error( "Unknown architecture", info );
            set_error( STATUS_NOT_REGISTRY_FILE );
            return 0;
        }
        if (prefix_type == PREFIX_UNKNOWN) prefix_type = type;
        else if (type != prefix_type)
        {
            file_read_error( "Mismatched architecture", info );
            set_error( STATUS_NOT_REGISTRY_FILE );
            return 0;
        }
    }
    /* ignore unknown options */
    return 1;
}

/* load a key option from the input file */
static int load_key_option( struct key *key, const char *buffer, struct file_load_info *info )
{
    const char *p;
    data_size_t len;

    if (buffer[0] == '#' && buffer[1] == 't' && buffer[2] == 'i' && buffer[3] == 'm' &&
        buffer[4] == 'e' && buffer[5] == '=')
    {
        timeout_t modif = 0;
        for (p = buffer + 6; *p; p++)
        {
            if (*p >= '0' && *p <= '9') modif = (modif << 4) | (*p - '0');
            else if (*p >= 'A' && *p <= 'F') modif = (modif << 4) | (*p - 'A' + 10);
            else if (*p >= 'a' && *p <= 'f') modif = (modif << 4) | (*p - 'a' + 10);
            else break;
        }
        update_key_time( key, modif );
    }
    if (buffer[0] == '#' && buffer[1] == 'c' && buffer[2] == 'l' && buffer[3] == 'a' &&
        buffer[4] == 's' && buffer[5] == 's' && buffer[6] == '=')
    {
        p = buffer + 7;
        if (*p++ != '"') return 0;
        if (!get_file_tmp_space( info, line_strlen( info, p ) * sizeof(WCHAR) )) return 0;
        len = info->tmplen;
        if (parse_strW( info->tmp, &len, p, '\"' ) == -1) return 0;
        free( key->class );
        if (!(key->class = memdup( info->tmp, len ))) len = 0;
        key->classlen = len;
    }
    if (buffer[0] == '#' && buffer[1] == 'l' && buffer[2] == 'i' && buffer[3] == 'n' && buffer[4] == 'k')
        key->flags |= KEY_SYMLINK;
    /* ignore unknown options */
    return 1;
}

/* parse a comma-separated list of hex digits */
static int parse_hex( unsigned char *dest, data_size_t *len, const char *buffer )
{
    const char *p = buffer;
    data_size_t count = 0;

    for (;;)
    {
        int d0 = hex_digit( p[0] );
        int d1, d2;
        unsigned int val;
        const char *q;

        if (d0 < 0) break;
        d1 = hex_digit( p[1] );
        d2 = hex_digit( p[2] );
        if (d1 >= 0 && d2 < 0)
        {
            val = ((unsigned int)d0 << 4) | (unsigned int)d1;
            q = p + 2;
        }
        else
        {
            val = (unsigned int)d0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && d2 >= 0)
            {
                val = (unsigned int)d2;
                q = p + 3;
            }
            else q = p + 1;
            for (;;)
            {
                int d = hex_digit( *q );
                if (d < 0) break;
                val = (val << 4) | (unsigned int)d;
                if (val > 0xff) return -1;
                q++;
            }
        }
        if (count++ >= *len) return -1;  /* dest buffer overflow */
        *dest++ = val;
        p = q;
        while (ascii_isspace(*p)) p++;
        if (*p == ',') p++;
        while (ascii_isspace(*p)) p++;
    }
    *len = count;
    return p - buffer;
}

/* parse a value name and create the corresponding value */
static struct key_value *parse_value_name( struct key *key, const char *buffer, data_size_t *len,
                                           struct file_load_info *info )
{
    struct key_value *value;
    struct unicode_str name;
    int index;

    if (!get_file_tmp_space( info, line_strlen( info, buffer ) * sizeof(WCHAR) )) return NULL;
    name.str = info->tmp;
    name.len = info->tmplen;
    if (buffer[0] == '@')
    {
        name.len = 0;
        *len = 1;
    }
    else
    {
        int r = parse_strW( info->tmp, &name.len, buffer + 1, '\"' );
        if (r == -1) goto error;
        *len = r + 1; /* for initial quote */
        name.len -= sizeof(WCHAR);  /* terminating null */
    }
    while (ascii_isspace(buffer[*len])) (*len)++;
    if (buffer[*len] != '=') goto error;
    (*len)++;
    while (ascii_isspace(buffer[*len])) (*len)++;
    if (!(value = find_value( key, name, &index ))) value = insert_value( key, name, index );
    return value;

 error:
    file_read_error( "Malformed value name", info );
    return NULL;
}

/* load a value from the input file */
static int load_value( struct key *key, const char *buffer, struct file_load_info *info )
{
    DWORD dw;
    void *ptr, *newptr;
    int res, type, parse_type;
    data_size_t maxlen, len;
    struct key_value *value;

    if (!(value = parse_value_name( key, buffer, &len, info ))) return 0;
    if (!(res = get_data_type( buffer + len, &type, &parse_type ))) goto error;
    buffer += len + res;

    switch(parse_type)
    {
    case REG_SZ:
        if (!get_file_tmp_space( info, line_strlen( info, buffer ) * sizeof(WCHAR) )) return 0;
        len = info->tmplen;
        if (parse_strW( info->tmp, &len, buffer, '\"' ) == -1) goto error;
        ptr = info->tmp;
        break;
    case REG_DWORD:
        dw = strtoul( buffer, NULL, 16 );
        ptr = &dw;
        len = sizeof(dw);
        break;
    case REG_BINARY:  /* hex digits */
        len = 0;
        for (;;)
        {
            maxlen = 1 + line_strlen( info, buffer ) / 2;  /* at least 2 chars for one hex byte */
            if (!get_file_tmp_space( info, len + maxlen )) return 0;
            if ((res = parse_hex( (unsigned char *)info->tmp + len, &maxlen, buffer )) == -1) goto error;
            len += maxlen;
            buffer += res;
            while (ascii_isspace(*buffer)) buffer++;
            if (!*buffer) break;
            if (*buffer != '\\') goto error;
            if (read_next_line( info) != 1) goto error;
            buffer = info->buffer;
            while (ascii_isspace(*buffer)) buffer++;
        }
        ptr = info->tmp;
        break;
    default:
        assert(0);
        ptr = NULL;  /* keep compiler quiet */
        break;
    }

    if (!len) newptr = NULL;
    else if (!(newptr = memdup( ptr, len ))) return 0;

    free( value->data );
    value->data = newptr;
    value->len  = len;
    value->type = type;
    return 1;

 error:
    file_read_error( "Malformed value", info );
    free( value->data );
    value->data = NULL;
    value->len  = 0;
    value->type = REG_NONE;
    return 0;
}

/* return the length (in path elements) of name that is part of the key name */
/* for instance if key is USER\foo\bar and name is foo\bar\baz, return 2 */
static int get_prefix_len( struct key *key, const char *name, struct file_load_info *info )
{
    WCHAR *p;
    int res;
    data_size_t len;

    if (!get_file_tmp_space( info, line_strlen( info, name ) * sizeof(WCHAR) )) return 0;

    len = info->tmplen;
    if (parse_strW( info->tmp, &len, name, ']' ) == -1)
    {
        file_read_error( "Malformed key", info );
        return 0;
    }
    for (p = info->tmp; *p; p++) if (*p == '\\') break;
    len = (p - info->tmp) * sizeof(WCHAR);
    for (res = 1; key != root_key; res++)
    {
        if (len == key->obj.name->len && !memicmp_strW( info->tmp, key->obj.name->name, len )) break;
        key = get_parent( key );
    }
    if (key == root_key) res = 0;  /* no matching name */
    return res;
}

/* load all the keys from the input file */
/* prefix_len is the number of key name prefixes to skip, or -1 for autodetection */
static void load_keys( struct key *key, const char *filename, FILE *f, int prefix_len )
{
    struct key *subkey = NULL;
    struct file_load_info info;
    timeout_t modif = current_time;
    char *p;

    info.filename = filename;
    info.file   = f;
    info.len    = 4;
    info.tmplen = 4;
    info.line   = 0;
    info.readpos = 0;
    info.readlen = 0;
    info.cache_depth = 0;
    memset( info.path_cache, 0, sizeof(info.path_cache) );
    if (!(info.buffer = mem_alloc( info.len )) ||
        !(info.tmp = mem_alloc( info.tmplen )) ||
        !(info.readbuf = mem_alloc( REGISTRY_READ_CHUNK )))
    {
        free( info.buffer );
        free( info.tmp );
        free( info.readbuf );
        return;
    }

    if ((read_next_line( &info ) != 1) ||
        strcmp( info.buffer, "WINE REGISTRY Version 2" ))
    {
        set_error( STATUS_NOT_REGISTRY_FILE );
        goto done;
    }

    while (read_next_line( &info ) == 1)
    {
        p = info.buffer;
        while (*p && ascii_isspace(*p)) p++;
        switch(*p)
        {
        case '[':   /* new key */
            if (subkey)
            {
                update_key_time( subkey, modif );
                release_object( subkey );
            }
            if (prefix_len == -1) prefix_len = get_prefix_len( key, p + 1, &info );
            if (!(subkey = load_key( key, p + 1, prefix_len, &info, &modif )))
                file_read_error( "Error creating key", &info );
            break;
        case '@':   /* default value */
        case '\"':  /* value */
            if (subkey) load_value( subkey, p, &info );
            else file_read_error( "Value without key", &info );
            break;
        case '#':   /* option */
            if (subkey) load_key_option( subkey, p, &info );
            else if (!load_global_option( p, &info )) goto done;
            break;
        case ';':   /* comment */
        case 0:     /* empty line */
            break;
        default:
            file_read_error( "Unrecognized input", &info );
            break;
        }
    }

 done:
    if (subkey)
    {
        update_key_time( subkey, modif );
        release_object( subkey );
    }
    release_path_cache( &info, 0 );
    free( info.buffer );
    free( info.tmp );
    free( info.readbuf );
}

/* load a part of the registry from a file */
static void load_registry( struct key *key, obj_handle_t handle )
{
    struct file *file;
    int fd;

    if (!(file = get_file_obj( current->process, handle, FILE_READ_DATA ))) return;
    fd = dup( get_file_unix_fd( file ) );
    release_object( file );
    if (fd != -1)
    {
        FILE *f = fdopen( fd, "r" );
        if (f)
        {
            load_keys( key, NULL, f, -1 );
            fclose( f );
        }
        else file_set_error();
    }
}

/* load one of the initial registry files */
static int load_init_registry_from_file( const char *filename, struct key *key )
{
    FILE *f;

    if ((f = fopen( filename, "r" )))
    {
        load_keys( key, filename, f, 0 );
        fclose( f );
        if (get_error() == STATUS_NOT_REGISTRY_FILE)
        {
            fprintf( stderr, "%s is not a valid registry file\n", filename );
            return 1;
        }
    }

    assert( save_branch_count < MAX_SAVE_BRANCH_INFO );

    save_branch_info[save_branch_count].filename = filename;
    save_branch_info[save_branch_count++].key = (struct key *)grab_object( key );
    make_object_permanent( &key->obj );
    return (f != NULL);
}

static WCHAR *format_user_registry_path( const struct sid *sid, struct unicode_str *path )
{
    char buffer[7 + 11 + 11 + 11 * ARRAY_SIZE(sid->sub_auth)];
    unsigned int i;
    int len;

    len = snprintf( buffer, sizeof(buffer), "User\\S-%u-%u", sid->revision,
                    ((unsigned int)sid->id_auth[2] << 24) |
                    ((unsigned int)sid->id_auth[3] << 16) |
                    ((unsigned int)sid->id_auth[4] << 8) |
                    ((unsigned int)sid->id_auth[5]) );
    for (i = 0; i < sid->sub_count; i++) len += snprintf( buffer + len, sizeof(buffer) - len, "-%u", sid->sub_auth[i] );
    return ascii_to_unicode_str( buffer, path );
}

#ifdef __aarch64__
static bool supports_aarch32(void)
{
#if defined(HAVE_SYS_PERSONALITY_H)
    int old = personality( PER_LINUX32 );
    if (old == -1) return false;
    personality( old );
    return true;
#endif
    return false;
}
#endif

static void init_supported_machines(void)
{
    unsigned int count = 0;
#ifdef __i386__
    if (prefix_type == PREFIX_32BIT) supported_machines[count++] = IMAGE_FILE_MACHINE_I386;
#elif defined(__x86_64__)
    if (prefix_type == PREFIX_64BIT) supported_machines[count++] = IMAGE_FILE_MACHINE_AMD64;
    supported_machines[count++] = IMAGE_FILE_MACHINE_I386;
#elif defined(__arm__)
    if (prefix_type == PREFIX_32BIT) supported_machines[count++] = IMAGE_FILE_MACHINE_ARMNT;
#elif defined(__aarch64__)
    if (prefix_type == PREFIX_64BIT)
    {
        supported_machines[count++] = IMAGE_FILE_MACHINE_ARM64;
        supported_machines[count++] = IMAGE_FILE_MACHINE_I386;
        if (supports_aarch32()) supported_machines[count++] = IMAGE_FILE_MACHINE_ARMNT;
        supported_machines[count++] = IMAGE_FILE_MACHINE_AMD64;
    }
#else
#error Unsupported machine
#endif
    supported_machines_count = count;
    native_machine = supported_machines[0];
}

/* registry initialisation */
void init_registry(void)
{
    static const WCHAR REGISTRY[] = {'\\','R','E','G','I','S','T','R','Y'};
    static const WCHAR HKLM[] = { 'M','a','c','h','i','n','e' };
    static const WCHAR HKU_default[] = { 'U','s','e','r','\\','.','D','e','f','a','u','l','t' };
    static const WCHAR classes_i386[] = {'S','o','f','t','w','a','r','e','\\',
                                         'C','l','a','s','s','e','s','\\',
                                         'W','o','w','6','4','3','2','N','o','d','e'};
    static const WCHAR classes_arm[] = {'S','o','f','t','w','a','r','e','\\',
                                        'C','l','a','s','s','e','s','\\',
                                        'W','o','w','A','A','3','2','N','o','d','e'};
    static const WCHAR perflib[] = {'S','o','f','t','w','a','r','e','\\',
                                    'M','i','c','r','o','s','o','f','t','\\',
                                    'W','i','n','d','o','w','s',' ','N','T','\\',
                                    'C','u','r','r','e','n','t','V','e','r','s','i','o','n','\\',
                                    'P','e','r','f','l','i','b','\\',
                                    '0','0','9'};
    static const WCHAR controlset[] = {'S','y','s','t','e','m','\\',
                                       'C','u','r','r','e','n','t','C','o','n','t','r','o','l','S','e','t'};
    static const WCHAR controlset001_path[] = {'\\','R','e','g','i','s','t','r','y','\\',
                                               'M','a','c','h','i','n','e','\\',
                                               'S','y','s','t','e','m','\\',
                                               'C','o','n','t','r','o','l','S','e','t','0','0','1'};
    static const struct unicode_str root_name = { REGISTRY, sizeof(REGISTRY) };
    static const struct unicode_str HKLM_name = { HKLM, sizeof(HKLM) };
    static const struct unicode_str HKU_name = { HKU_default, sizeof(HKU_default) };
    static const struct unicode_str perflib_name = { perflib, sizeof(perflib) };
    static const struct unicode_str controlset_name = { controlset, sizeof(controlset) };

    WCHAR *current_user_path;
    struct unicode_str current_user_str;
    struct key *key, *hklm, *hkcu;
    unsigned int i;
    char *p;
    struct key_init_data data = { .modif = current_time };
    struct object_params params = { .ops = &key_ops, .name = root_name,
                                    .attr = OBJ_PERMANENT, .init_data = &data };


    /* switch to the config dir */

    if (fchdir( config_dir_fd ) == -1) fatal_error( "chdir to config dir: %s\n", strerror( errno ));

    /* create the root key */
    root_key = create_named_object( &params );
    assert( root_key );
    release_object( root_key );

    /* load system.reg into Registry\Machine */

    if (!(hklm = create_key_recursive( root_key, HKLM_name, current_time )))
        fatal_error( "could not create Machine registry key\n" );

    if (!load_init_registry_from_file( "system.reg", hklm ))
    {
        if ((p = getenv( "WINEARCH" )) && !strcmp( p, "win32" ))
            prefix_type = PREFIX_32BIT;
        else
            prefix_type = sizeof(void *) > sizeof(int) ? PREFIX_64BIT : PREFIX_32BIT;

        if ((key = create_key_recursive( hklm, controlset_name, current_time )))
        {
            key->flags |= KEY_SYMLINK;
            set_value( key, symlink_str, REG_LINK, controlset001_path, sizeof(controlset001_path) );
            release_object( key );
        }
    }
    else if (prefix_type == PREFIX_UNKNOWN)
        prefix_type = PREFIX_32BIT;

    init_supported_machines();

    /* load userdef.reg into Registry\User\.Default */

    if (!(key = create_key_recursive( root_key, HKU_name, current_time )))
        fatal_error( "could not create User\\.Default registry key\n" );

    load_init_registry_from_file( "userdef.reg", key );
    release_object( key );

    /* load user.reg into HKEY_CURRENT_USER */

    /* FIXME: match default user in token.c. should get from process token instead */
    current_user_path = format_user_registry_path( &local_user_sid, &current_user_str );
    if (!current_user_path ||
        !(hkcu = create_key_recursive( root_key, current_user_str, current_time )))
        fatal_error( "could not create HKEY_CURRENT_USER registry key\n" );
    free( current_user_path );
    load_init_registry_from_file( "user.reg", hkcu );

    /* set the shared flag on Software\Classes\Wow6432Node for all platforms */
    for (i = 1; i < supported_machines_count; i++)
    {
        struct unicode_str name;

        switch (supported_machines[i])
        {
        case IMAGE_FILE_MACHINE_I386:  name.str = classes_i386;  name.len = sizeof(classes_i386);  break;
        case IMAGE_FILE_MACHINE_ARMNT: name.str = classes_arm;   name.len = sizeof(classes_arm);   break;
        default: continue;
        }
        if ((key = create_key_recursive( hklm, name, current_time )))
        {
            key->flags |= KEY_WOWSHARE;
            release_object( key );
        }
        /* FIXME: handle HKCU too */
    }

    if ((key = create_key_recursive( hklm, perflib_name, current_time )))
    {
        key->flags |= KEY_PREDEF;
        release_object( key );
    }

    release_object( hklm );
    release_object( hkcu );

    /* start the periodic save timer */
    set_periodic_save_timer();

    /* create windows directories */

    if (!mkdir( "drive_c/windows", 0777 ))
    {
        mkdir( "drive_c/windows/system32", 0777 );
        for (i = 1; i < supported_machines_count; i++)
        {
            switch (supported_machines[i])
            {
            case IMAGE_FILE_MACHINE_I386:  mkdir( "drive_c/windows/syswow64", 0777 ); break;
            case IMAGE_FILE_MACHINE_ARMNT: mkdir( "drive_c/windows/sysarm32", 0777 ); break;
            }
        }
    }

    /* go back to the server dir */
    if (fchdir( server_dir_fd ) == -1) fatal_error( "chdir to server dir: %s\n", strerror( errno ));
    init_reg_shm();
}

/* save a registry branch to a file */
static void save_all_subkeys( struct key *key, FILE *f )
{
    fprintf( f, "WINE REGISTRY Version 2\n" );
    fprintf( f, ";; All keys relative to " );
    dump_path( key, NULL, f );
    fprintf( f, "\n" );
    switch (prefix_type)
    {
    case PREFIX_32BIT:
        fprintf( f, "\n#arch=win32\n" );
        break;
    case PREFIX_64BIT:
        fprintf( f, "\n#arch=win64\n" );
        break;
    default:
        break;
    }
    save_subkeys( key, key, f );
}

/* save a registry branch to a file handle */
static void save_registry( struct key *key, obj_handle_t handle )
{
    struct file *file;
    int fd;

    if (!(file = get_file_obj( current->process, handle, FILE_WRITE_DATA ))) return;
    fd = dup( get_file_unix_fd( file ) );
    release_object( file );
    if (fd != -1)
    {
        FILE *f = fdopen( fd, "w" );
        if (f)
        {
            save_all_subkeys( key, f );
            if (fclose( f )) file_set_error();
        }
        else
        {
            file_set_error();
            close( fd );
        }
    }
}

/* save a registry branch to a file */
static int save_branch( struct key *key, const char *filename )
{
    struct stat st;
    char tmp[32];
    int fd, count = 0, ret = 0;
    FILE *f;

    if (!(key->flags & KEY_DIRTY))
    {
        if (debug_level > 1) dump_operation( key, NULL, "Not saving clean" );
        return 1;
    }
    tmp[0] = 0;

    /* test the file type */

    if ((fd = open( filename, O_WRONLY )) != -1)
    {
        /* if file is not a regular file or has multiple links or is accessed
         * via symbolic links, write directly into it; otherwise use a temp file */
        if (!lstat( filename, &st ) && (!S_ISREG(st.st_mode) || st.st_nlink > 1))
        {
            ftruncate( fd, 0 );
            goto save;
        }
        close( fd );
    }

    /* create a temp file */

    for (;;)
    {
        snprintf( tmp, sizeof(tmp), "reg%lx%04x.tmp", (long) getpid(), count++ );
        if ((fd = open( tmp, O_CREAT | O_EXCL | O_WRONLY, 0666 )) != -1) break;
        if (errno != EEXIST) goto done;
        close( fd );
    }

    /* now save to it */

 save:
    if (!(f = fdopen( fd, "w" )))
    {
        if (tmp[0]) unlink( tmp );
        close( fd );
        goto done;
    }

    if (debug_level > 1)
    {
        fprintf( stderr, "%s: ", filename );
        dump_operation( key, NULL, "saving" );
    }

    save_all_subkeys( key, f );
    ret = !fclose(f);

    if (tmp[0])
    {
        /* if successfully written, rename to final name */
        if (ret) ret = !rename( tmp, filename );
        if (!ret) unlink( tmp );
    }

done:
    if (ret) make_clean( key );
    return ret;
}

/* periodic saving of the registry */
static void periodic_save( void *arg )
{
    int i;

    if (fchdir( config_dir_fd ) == -1) return;
    save_timeout_user = NULL;
    for (i = 0; i < save_branch_count; i++)
        save_branch( save_branch_info[i].key, save_branch_info[i].filename );
    if (fchdir( server_dir_fd ) == -1) fatal_error( "chdir to server dir: %s\n", strerror( errno ));
    set_periodic_save_timer();
}

/* start the periodic save timer */
static void set_periodic_save_timer(void)
{
    if (save_timeout_user) remove_timeout_user( save_timeout_user );
    save_timeout_user = add_timeout_user( save_period, periodic_save, NULL );
}

/* save the modified registry branches to disk */
void flush_registry(void)
{
    int i;

    if (fchdir( config_dir_fd ) == -1) return;
    for (i = 0; i < save_branch_count; i++)
    {
        if (!save_branch( save_branch_info[i].key, save_branch_info[i].filename ))
        {
            fprintf( stderr, "wineserver: could not save registry branch to %s",
                     save_branch_info[i].filename );
            perror( " " );
        }
    }
    if (fchdir( server_dir_fd ) == -1) fatal_error( "chdir to server dir: %s\n", strerror( errno ));
}


/* create a registry key */
DECL_HANDLER(create_key)
{
    struct key *key, *parent = NULL;
    unsigned int access = req->access;
    struct key_init_data data = { .options = req->options, .modif = current_time };
    struct object_params params = { .ops = &key_ops, .init_data = &data };

    if (!get_req_object_attributes( &params )) return;
    if (params.root) release_object( params.root );
    data.class = get_req_data_after_objattr( &params, &data.classlen );

    if (!is_wow64_process( current->process )) access = (access & ~KEY_WOW64_32KEY) | KEY_WOW64_64KEY;
    if (!(access & KEY_WOW64_64KEY)) params.attr |= OBJ_KEY_WOW64;
    if (req->options & REG_OPTION_CREATE_LINK) params.attr = (params.attr & ~OBJ_OPENIF) | OBJ_OPENLINK;

    if (params.objattr->rootdir)
    {
        if (!(parent = get_hkey_obj( params.objattr->rootdir, 0 ))) return;
        params.root = get_wow6432_parent( parent, access, params.name );
    }

    if ((key = params.name.len ? create_named_object( &params ) : open_named_object( &params )))
    {
        uint32_t kve, can_query;

        if (!params.name.len || get_error() == STATUS_OBJECT_NAME_EXISTS)
        {
            if (key->flags & KEY_PREDEF) set_error( STATUS_PREDEFINED_HANDLE );
            if (!(access & KEY_WOW64_64KEY)) key = grab_wow6432node( key );
            reply->hkey = alloc_handle( current->process, key, access, params.attr );
        }
        else
        {
            struct key *real_parent = get_parent( key );
            reply->hkey = alloc_handle_no_access_check( current->process, key,
                                                        access, params.attr );
            if (parent) touch_key( real_parent, REG_NOTIFY_CHANGE_NAME );
            reg_shm_bump_tree_epoch();
            if (parent)
            {
                reg_shm_touch_tree( parent->key_id );
                reg_shm_sync_key( parent );
            }
            if (real_parent && real_parent != parent)
            {
                reg_shm_touch_tree( real_parent->key_id );
                reg_shm_sync_key( real_parent );
            }
            if (debug_level > 1) dump_operation( key, NULL, "Create" );
        }
        can_query = !(key->flags & KEY_PREDEF) &&
                    (access & (KEY_QUERY_VALUE | GENERIC_READ | GENERIC_EXECUTE | GENERIC_ALL | MAXIMUM_ALLOWED));
        kve = reg_shm_sync_key( key );
        if (reply->hkey)
            reg_shm_set_handle( current->process->id, reply->hkey, key->key_id, can_query );
        if (can_query)
            reg_shm_prepopulate_vals( key, kve );
        release_object( key );
    }

    if (parent) release_object( parent );
}

/* open a registry key */
DECL_HANDLER(open_key)
{
    struct key *key, *parent = NULL;
    unsigned int access = req->access;
    struct object_params params = { .ops = &key_ops, .name = get_req_unicode_str(),
                                    .attr = req->attributes };

    if (!is_wow64_process( current->process )) access = (access & ~KEY_WOW64_32KEY) | KEY_WOW64_64KEY;
    if (!(access & KEY_WOW64_64KEY)) params.attr |= OBJ_KEY_WOW64;

    if (req->parent)
    {
        if (!(parent = get_hkey_obj( req->parent, 0 ))) return;
        params.root = get_wow6432_parent( parent, access, params.name );
    }

    if ((key = open_named_object( &params )))
    {
        uint32_t kve, can_query;

        if (!(access & KEY_WOW64_64KEY)) key = grab_wow6432node( key );
        if (key->flags & KEY_PREDEF) set_error( STATUS_PREDEFINED_HANDLE );
        reply->hkey = alloc_handle( current->process, key, access, req->attributes );
        can_query = !(key->flags & KEY_PREDEF) &&
                    (access & (KEY_QUERY_VALUE | GENERIC_READ | GENERIC_EXECUTE | GENERIC_ALL | MAXIMUM_ALLOWED));
        kve = reg_shm_sync_key( key );
        if (reply->hkey)
            reg_shm_set_handle( current->process->id, reply->hkey, key->key_id, can_query );
        if (can_query)
            reg_shm_prepopulate_vals( key, kve );
        if (debug_level > 1) dump_operation( key, NULL, "Open" );
        release_object( key );
    }
    else if (get_error() == STATUS_OBJECT_NAME_NOT_FOUND &&
             (req->attributes & ~(OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE)) == 0 &&
             params.name.len > 0 && params.name.len <= REG_SHM_NEG_MAX_NAME)
    {
        uint32_t wow_flags = (req->access & (KEY_WOW64_32KEY | KEY_WOW64_64KEY)) |
                             (is_wow64_process( current->process ) ? 1u : 0u);
        reg_shm_set_neg_open( parent ? parent->key_id : 0, wow_flags, params.name.str, params.name.len );
        if (parent) reg_shm_sync_key( parent );
    }
    if (parent) release_object( parent );
}

/* delete a registry key */
DECL_HANDLER(delete_key)
{
    struct key *key = (struct key *)get_handle_obj( current->process, req->hkey, DELETE, &key_ops );

    if (key)
    {
        delete_key( key, 0 );
        reg_shm_bump_val_epoch();
        reg_shm_bump_tree_epoch();
        release_object( key );
    }
}

/* flush a registry key */
DECL_HANDLER(flush_key)
{
    struct key *key = get_hkey_obj( req->hkey, 0 );
    if (key)
    {
        /* we don't need to do anything here with the current implementation */
        release_object( key );
    }
}

/* enumerate registry subkeys */
DECL_HANDLER(enum_key)
{
    struct key *key;

    if ((key = get_hkey_obj( req->hkey, req->index == -1 ? 0 : KEY_ENUMERATE_SUB_KEYS )))
    {
        enum_key( key, req->index, req->info_class, reply );
        if (!get_error() && !(key->flags & KEY_DELETED)) reg_shm_fill_enum( key );
        release_object( key );
    }
}

/* set a value of a registry key */
DECL_HANDLER(set_key_value)
{
    struct key *key;
    struct unicode_str name;

    if (req->namelen > get_req_data_size())
    {
        set_error( STATUS_INVALID_PARAMETER );
        return;
    }
    name.str = get_req_data();
    name.len = (req->namelen / sizeof(WCHAR)) * sizeof(WCHAR);

    if ((key = get_hkey_obj( req->hkey, KEY_SET_VALUE )))
    {
        data_size_t datalen = get_req_data_size() - req->namelen;
        const char *data = (const char *)get_req_data() + req->namelen;

        set_value( key, name, req->type, data, datalen );
        release_object( key );
    }
}

/* retrieve the value of a registry key */
DECL_HANDLER(get_key_value)
{
    struct key *key;
    struct unicode_str name = get_req_unicode_str();

    reply->total = 0;
    if ((key = get_hkey_obj( req->hkey, KEY_QUERY_VALUE )))
    {
        reg_shm_set_handle( current->process->id, req->hkey, key->key_id, !(key->flags & KEY_PREDEF) );
        get_value( key, name, &reply->type, &reply->total );
        release_object( key );
    }
}

/* enumerate the value of a registry key */
DECL_HANDLER(enum_key_value)
{
    struct key *key;

    if ((key = get_hkey_obj( req->hkey, KEY_QUERY_VALUE )))
    {
        enum_value( key, req->index, req->info_class, reply );
        if (!get_error() && !(key->flags & KEY_DELETED)) reg_shm_fill_enum( key );
        release_object( key );
    }
}

/* delete a value of a registry key */
DECL_HANDLER(delete_key_value)
{
    struct key *key;
    struct unicode_str name = get_req_unicode_str();

    if ((key = get_hkey_obj( req->hkey, KEY_SET_VALUE )))
    {
        delete_value( key, name );
        release_object( key );
    }
}

/* load a registry branch from a file */
DECL_HANDLER(load_registry)
{
    struct key *key, *parent = NULL;
    struct key_init_data data = { .modif = current_time };
    struct object_params params = { .ops = &key_ops, .init_data = &data };

    if (!get_req_object_attributes( &params )) return;
    if (params.root) release_object( params.root );

    if (!thread_single_check_privilege( current, SeRestorePrivilege ))
    {
        set_error( STATUS_PRIVILEGE_NOT_HELD );
        return;
    }
    if (params.objattr->rootdir)
    {
        if (!(parent = get_hkey_obj( params.objattr->rootdir, 0 ))) return;
        params.root = &parent->obj;
    }

    if ((key = create_named_object( &params )))
    {
        load_registry( key, req->file );
        reg_shm_bump_val_epoch();
        reg_shm_bump_tree_epoch();
        reg_shm_touch_val( key->key_id );
        reg_shm_touch_tree( key->key_id );
        release_object( key );
    }
    if (parent) release_object( parent );
}

DECL_HANDLER(unload_registry)
{
    struct key *key, *parent = NULL;
    struct object_params params = { .ops = &key_ops, .name = get_req_unicode_str(),
                                    .attr = req->attributes };

    if (!thread_single_check_privilege( current, SeRestorePrivilege ))
    {
        set_error( STATUS_PRIVILEGE_NOT_HELD );
        return;
    }

    if (req->parent)
    {
        if (!(parent = get_hkey_obj( req->parent, 0 ))) return;
        params.root = &parent->obj;
    }

    if ((key = open_named_object( &params )))
    {
        if (key->obj.handle_count)
            set_error( STATUS_CANNOT_DELETE );
        else if (key->obj.is_permanent)
            set_error( STATUS_ACCESS_DENIED );
        else
        {
            delete_key( key, 1 );     /* FIXME */
            reg_shm_bump_val_epoch();
            reg_shm_bump_tree_epoch();
        }
        release_object( key );
    }
    if (parent) release_object( parent );
}

/* save a registry branch to a file */
DECL_HANDLER(save_registry)
{
    struct key *key;

    if (!thread_single_check_privilege( current, SeBackupPrivilege ))
    {
        set_error( STATUS_PRIVILEGE_NOT_HELD );
        return;
    }

    if ((key = get_hkey_obj( req->hkey, 0 )))
    {
        save_registry( key, req->file );
        release_object( key );
    }
}

/* add a registry key change notification */
DECL_HANDLER(set_registry_notification)
{
    struct key *key;
    struct event *event;
    struct notify *notify;

    key = get_hkey_obj( req->hkey, KEY_NOTIFY );
    if (key)
    {
        event = get_event_obj( current->process, req->event, SYNCHRONIZE );
        if (event)
        {
            notify = find_notify( key, current->process, req->hkey );
            if (!notify)
            {
                notify = mem_alloc( sizeof(*notify) );
                if (notify)
                {
                    notify->events  = NULL;
                    notify->event_count = 0;
                    notify->subtree = req->subtree;
                    notify->filter  = req->filter;
                    notify->hkey    = req->hkey;
                    notify->process = current->process;
                    list_add_head( &key->notify_list, &notify->entry );
                }
            }
            if (notify)
            {
                struct event **new_array;

                if ((new_array = realloc( notify->events, (notify->event_count + 1) * sizeof(*notify->events) )))
                {
                    notify->events = new_array;
                    notify->events[notify->event_count++] = (struct event *)grab_object( event );
                    reset_event( event );
                    set_error( STATUS_PENDING );
                }
                else set_error( STATUS_NO_MEMORY );
            }
            release_object( event );
        }
        release_object( key );
    }
}

/* rename a registry key */
DECL_HANDLER(rename_key)
{
    struct unicode_str name = get_req_unicode_str();
    struct key *key;

    key = get_hkey_obj( req->hkey, KEY_WRITE );
    if (key)
    {
        rename_key( key, name );
        reg_shm_bump_val_epoch();
        reg_shm_bump_tree_epoch();
        release_object( key );
    }
}
