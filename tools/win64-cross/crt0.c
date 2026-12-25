/*
 * Minimal console-program runtime for hmp3.exe on 64-bit Windows.
 *
 * hmp3 needs very little from a C runtime: msvcrt.dll (present on every
 * Windows version) supplies stdio, string, heap and math functions. This file
 * provides the rest of what a MinGW-style program expects: the entry point,
 * __main (global constructors), the stdio stream accessor of the UCRT-style
 * headers, 64-bit file seeking, exp2/sqrtf, and the C++ operator new/delete
 * and static-guard helpers. Built with -fno-builtin -fno-math-errno.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <io.h>
#include <math.h>

/* ---- msvcrt.dll entry points not declared by the headers ---- */
typedef struct
{
    int newmode;
} hx_startupinfo;
extern int __cdecl __getmainargs ( int *argc, char ***argv, char ***envp,
                                   int dowildcard, hx_startupinfo * si );
extern void __cdecl __set_app_type ( int type );
/* __iob_func and _filelengthi64 are declared by stdio.h and io.h */

extern int main ( int argc, char **argv, char **envp );

/* ---- global constructors / destructors (lists provided by lld) ---- */
typedef void ( *hx_func_ptr ) ( void );
extern hx_func_ptr __CTOR_LIST__[];
extern hx_func_ptr __DTOR_LIST__[];

static void
hx_global_dtors ( void )
{
    static hx_func_ptr *p = __DTOR_LIST__ + 1;
    while ( *p )
    {
        ( *p ) ( );
        p++;
    }
}

static void
hx_global_ctors ( void )
{
    unsigned long n = ( unsigned long ) ( uintptr_t ) __CTOR_LIST__[0];
    unsigned long i;

    if ( n == ( unsigned long ) -1 )
        for ( n = 0; __CTOR_LIST__[n + 1] != 0; n++ )
            ;
    for ( i = n; i >= 1; i-- )
        __CTOR_LIST__[i] ( );
    atexit ( hx_global_dtors );
}

void
__main ( void )                 /* called by the compiler at the top of main() */
{
    static int done = 0;
    if ( !done )
    {
        done = 1;
        hx_global_ctors ( );
    }
}

/* ---- entry point ---- */
int
mainCRTStartup ( void )
{
    int argc = 0, ret;
    char **argv = NULL, **envp = NULL;
    hx_startupinfo si = { 0 };

    __set_app_type ( 1 );       /* _CONSOLE_APP */
    if ( __getmainargs ( &argc, &argv, &envp, 0, &si ) < 0 )
    {
        fputs ( "cannot read the command line\n", stderr );
        exit ( 255 );
    }
    ret = main ( argc, argv, envp );
    exit ( ret );               /* flushes stdio, runs atexit handlers */
    return ret;
}

/* ---- stdio stream accessor used by the MinGW headers ---- */
static FILE *__cdecl
hx_acrt_iob_func ( unsigned index )
{
    return &( __iob_func ( )[index] );
}
FILE *( __cdecl * __imp___acrt_iob_func ) ( unsigned ) = hx_acrt_iob_func;

/* ---- 64-bit seek/tell on top of fgetpos/fsetpos (fpos_t is 64-bit) ---- */
static __int64 __cdecl
hx_ftelli64 ( FILE * f )
{
    fpos_t pos;
    if ( fgetpos ( f, &pos ) != 0 )
        return -1;
    return ( __int64 ) pos;
}

static int __cdecl
hx_fseeki64 ( FILE * f, __int64 offset, int whence )
{
    fpos_t pos;

    switch ( whence )
    {
    case SEEK_SET:
        pos = ( fpos_t ) offset;
        break;
    case SEEK_CUR:
        if ( fgetpos ( f, &pos ) != 0 )
            return -1;
        pos += offset;
        break;
    case SEEK_END:
        {
            __int64 len;
            if ( fflush ( f ) != 0 )
                return -1;
            len = _filelengthi64 ( _fileno ( f ) );
            if ( len < 0 )
                return -1;
            pos = ( fpos_t ) ( len + offset );
            break;
        }
    default:
        return -1;
    }
    if ( pos < 0 )
        return -1;
    return fsetpos ( f, &pos );
}
__int64 ( __cdecl * __imp__ftelli64 ) ( FILE * ) = hx_ftelli64;
int ( __cdecl * __imp__fseeki64 ) ( FILE *, __int64, int ) = hx_fseeki64;

/* ---- C99 math missing from msvcrt.dll (clang turns pow(2,x) into exp2) ---- */
double
exp2 ( double x )
{
    return pow ( 2.0, x );      /* this file is built with -fno-builtin */
}

float
sqrtf ( float x )
{
    return __builtin_sqrtf ( x );       /* sqrtss, -fno-math-errno */
}

/* ---- C++ runtime pieces (no exceptions, single thread) ---- */
void *
_Znwy ( unsigned long long n )  /* operator new(size_t) */
{
    void *p = malloc ( n ? n : 1 );
    if ( p == NULL )
        abort ( );
    return p;
}

void *
_Znay ( unsigned long long n )  /* operator new[](size_t) */
{
    return _Znwy ( n );
}

void
_ZdlPv ( void *p )              /* operator delete(void*) */
{
    free ( p );
}

void
_ZdaPv ( void *p )              /* operator delete[](void*) */
{
    free ( p );
}

void
_ZdlPvy ( void *p, unsigned long long n )       /* sized delete */
{
    ( void ) n;
    free ( p );
}

void
_ZdaPvy ( void *p, unsigned long long n )
{
    ( void ) n;
    free ( p );
}

int
__cxa_guard_acquire ( int64_t * g )
{
    return *( volatile char * ) g == 0;
}

void
__cxa_guard_release ( int64_t * g )
{
    *( volatile char * ) g = 1;
}

void
__cxa_guard_abort ( int64_t * g )
{
    ( void ) g;
}

void
__cxa_pure_virtual ( void )
{
    fputs ( "pure virtual call\n", stderr );
    abort ( );
}
