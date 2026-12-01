/**
 * @file    runtime.c
 * @brief   [L1 BSP / Chip] newlib 시스템콜 최소 구현 (1601.DMA_EX runtime.c 기반)
 * @details Load Port는 UART·printf·동적 메모리를 사용하지 않는다. (MISRA : 동적 메모리 금지)
 *          라이브러리가 링크 시 요구할 경우를 대비해 빈 구현만 둔다.
 *            - _sbrk  : 힙 미사용 -> 항상 실패 반환
 *            - _write : 출력 장치 없음 -> 버림
 *            - _read  : 입력 장치 없음 -> 0 바이트
 *          (기존 프레임워크의 USART2 송수신 코드는 제거)
 */
#include <sys/stat.h>
#include <errno.h>

#define RUNTIME_SBRK_FAIL   ((void *)-1)

void *_sbrk(int inc)
{
    (void)inc;
    errno = ENOMEM;
    return RUNTIME_SBRK_FAIL;
}

int _write(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    return len;
}

int _read(int file, char *ptr, int len)
{
    (void)file;
    (void)ptr;
    (void)len;
    return 0;
}

int _lseek(int file, int ptr, int dir)
{
    (void)file;
    (void)ptr;
    (void)dir;
    return 0;
}

int _close(int file)
{
    (void)file;
    return -1;
}

int _fstat(int file, struct stat *p_stStat)
{
    (void)file;
    p_stStat->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int file)
{
    (void)file;
    return 1;
}

int _getpid(void)
{
    return 1;
}

int _kill(int pid, int sig)
{
    (void)pid;
    (void)sig;
    errno = EINVAL;
    return -1;
}
