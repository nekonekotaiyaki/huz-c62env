//--------------------------------------------------------------------------------------------------
// File		: fsheap.c
// Desc		: ファイルシステムのヒープ。fsys_init でアプリからもらった領域を、切り分ける
//
// 【CAUTION】fsys_m_init、fsys_malloc、fsys_free、fsys_setblock は、FSYS.H に形があるだけで、FILELIB.TXT に説明がない。
// 名前から、次のように決めた。成功と失敗の値は、実機に合わせた（fsys_m_init と、おかしなものを渡した fsys_free は、試していない）
//   fsys_m_init   ヒープを作り直す。0 を返す
//   fsys_malloc   足りなければ 0
//   fsys_free     0 を返す。渡したものがおかしければ、負の数
//   fsys_setblock 場所を変えずに、大きさを変える。広げられなければ、負の数
//--------------------------------------------------------------------------------------------------
#include "fsys.h"

// 領域は、すき間なく並ぶ。先頭の8バイトが、大きさ（この8バイトを含む）と、使っているかの印
typedef struct {
	unsigned long	size;
	unsigned long	state;
} FSBLOCK;

#define	BLOCK_FREE		(0x45455246)
#define	BLOCK_USED		(0x44455355)
#define	BLOCK_HEAD		((int)sizeof(FSBLOCK))
#define	BLOCK_ALIGN(n)	(((n) + 3) & ~3)

static FSBLOCK *FindBlock(FSWORK *work, void *address);
static void JoinFree(FSWORK *work, FSBLOCK *block);
static void SplitBlock(FSBLOCK *block, unsigned long size);

//--------------------------------------------------------------------------------------------------
// FindBlock
// Desc		: 使っている領域を探す
// Param	: 状態
//			: fsys_malloc が返した場所
// Return	: 領域。なければ 0
//--------------------------------------------------------------------------------------------------
static FSBLOCK *FindBlock(FSWORK *work, void *address)
{
	unsigned char *p;

	p = work->heapTop;
	while (p < work->heapEnd) {
		if ((void *)(p + BLOCK_HEAD) == address) {
			return ((((FSBLOCK *)p)->state == BLOCK_USED) ? (FSBLOCK *)p : 0);
		}
		if (((FSBLOCK *)p)->size == 0) {
			break;				// 壊れている
		}
		p += ((FSBLOCK *)p)->size;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// JoinFree
// Desc		: 続いている空きの領域を、つなげる
// Param	: 状態
//			: 領域
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void JoinFree(FSWORK *work, FSBLOCK *block)
{
	FSBLOCK *next;

	for (;;) {
		next = (FSBLOCK *)((unsigned char *)block + block->size);
		if (((unsigned char *)next >= work->heapEnd) || (next->state != BLOCK_FREE)) {
			break;
		}
		block->size += next->size;
	}
}
//--------------------------------------------------------------------------------------------------
// SplitBlock
// Desc		: 領域の余りを、空きの領域にする。余りが小さすぎれば、分けない
// Param	: 領域
//			: 使う大きさ（先頭の8バイトを含む）
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SplitBlock(FSBLOCK *block, unsigned long size)
{
	FSBLOCK *rest;

	if (block->size - size <= BLOCK_HEAD) {
		return;
	}
	rest = (FSBLOCK *)((unsigned char *)block + size);
	rest->size = block->size - size;
	rest->state = BLOCK_FREE;
	block->size = size;
}

//--------------------------------------------------------------------------------------------------
// fsys_m_init
// Desc		: ヒープを作る。前の中身は、なくなる
// Param	: 先頭
//			: 終わり（この手前まで使う）
// Return	: 0。狭すぎれば、エラー
//--------------------------------------------------------------------------------------------------
int fsys_m_init(unsigned char *top, unsigned char *end)
{
	FSWORK *work;
	FSBLOCK *block;

	work = fsWork();
	while (((unsigned long)top & 3) != 0) {
		top++;
	}
	while (((unsigned long)end & 3) != 0) {
		end--;
	}
	if ((end <= top) || ((unsigned long)(end - top) <= BLOCK_HEAD)) {
		return (FSERR_NO_MEMORY);
	}
	work->heapTop = top;
	work->heapEnd = end;
	block = (FSBLOCK *)top;
	block->size = (unsigned long)(end - top);
	block->state = BLOCK_FREE;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_malloc
// Desc		: 領域をもらう。先頭から見て、最初に足りるところを使う
// Param	: バイト数
// Return	: 場所。足りなければ 0
//--------------------------------------------------------------------------------------------------
void *fsys_malloc(int size)
{
	FSWORK *work;
	FSBLOCK *block;
	unsigned char *p;
	unsigned long need;

	work = fsWork();
	if ((size <= 0) || (work->heapTop == 0)) {
		return (0);
	}
	need = (unsigned long)BLOCK_ALIGN(size) + BLOCK_HEAD;
	p = work->heapTop;
	while (p < work->heapEnd) {
		block = (FSBLOCK *)p;
		if (block->state == BLOCK_FREE) {
			JoinFree(work, block);
			if (block->size >= need) {
				SplitBlock(block, need);
				block->state = BLOCK_USED;
				return ((void *)(p + BLOCK_HEAD));
			}
		}
		else if (block->state != BLOCK_USED) {
			break;				// 壊れている
		}
		p += block->size;
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_free
// Desc		: 領域を返す
// Param	: fsys_malloc が返した場所
// Return	: 0。渡したものがおかしければ、エラー
//--------------------------------------------------------------------------------------------------
int fsys_free(void *address)
{
	FSBLOCK *block;

	block = FindBlock(fsWork(), address);
	if (block == 0) {
		return (FSERR_PARAM);
	}
	block->state = BLOCK_FREE;
	return (0);
}
//--------------------------------------------------------------------------------------------------
// fsys_setblock
// Desc		: 領域の大きさを、場所を変えずに変える
// Param	: fsys_malloc が返した場所
//			: 新しいバイト数
// Return	: 0。広げられなければ、エラー（大きさは、前のまま）
//--------------------------------------------------------------------------------------------------
int fsys_setblock(char *address, int size)
{
	FSWORK *work;
	FSBLOCK *block;
	FSBLOCK *next;
	unsigned long need;

	work = fsWork();
	block = FindBlock(work, (void *)address);
	if ((block == 0) || (size <= 0)) {
		return (FSERR_PARAM);
	}
	need = (unsigned long)BLOCK_ALIGN(size) + BLOCK_HEAD;
	if (block->size < need) {
		next = (FSBLOCK *)((unsigned char *)block + block->size);
		if (((unsigned char *)next >= work->heapEnd) || (next->state != BLOCK_FREE)) {
			return (FSERR_PARAM);			// 実機は -1
		}
		JoinFree(work, next);
		if (block->size + next->size < need) {
			return (FSERR_PARAM);
		}
		block->size += next->size;
	}
	SplitBlock(block, need);
	return (0);
}
