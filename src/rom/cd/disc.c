//--------------------------------------------------------------------------------------------------
// File		: disc.c
// Desc		: CD から起動するプログラムを調べて、読み込む
//
// 起動できる CD は、最初のデータのトラックに、次の順で並んでいる（1ブロック 2048 バイト）
//   0   登録ブロック（REGIST.BIN。huz-c62tool の cdmake --regist が作る）
//   1   インフォメーションブロック（INFO.BIN）
//   2〜 プログラムなど
//
// 出典: インフォメーションブロックの並びは、SDK のサンプルの INFO.S。BootInfo は、SDK の SYSWORK.H
//--------------------------------------------------------------------------------------------------
#include "disc.h"
#include "cd.h"

// 登録ブロックの識別文字列。変えるときは、huz-c62tool の src/cdmake/cderegist.cpp も同じにすること
static const char sRegistId[] = "Huz on HuC62 chipset Emulation System";

// インフォメーションブロック
#define	INFO_TITLE			(0x00)
#define	INFO_START			(0x20)		// プログラムの位置（登録ブロックを 0 とした番号）
#define	INFO_BLOCKS			(0x24)
#define	INFO_ADDRESS		(0x28)
#define	INFO_ENTRY			(0x2C)

// 読み込める範囲。下はシステムの作業領域、上は ROM が使っているスタック
#define	LOAD_BOTTOM			(0x00008000UL)
#define	LOAD_TOP			(0x001F0000UL)

// アプリに渡す、起動の情報
typedef struct {
	int		scsiId;
	long	track;
	long	blockOffset;
	void	*exec;
	int		error;
} BOOTINFO;
#define	BOOT_INFO			((volatile BOOTINFO *)0x7F40)

// プログラムが終わったときに飛ぶ所（割り込みベクタの表の9番目）。jr 命令を置く
#define	EXIT_VECTOR			(0x7FE4)
#define	ROM_ENTRY			(0xFFF00000UL)
#define	OPCODE_JR			(0xA800)

static unsigned long GetLong(const unsigned char *p);
static void SetExitVector(void);

//--------------------------------------------------------------------------------------------------
// GetLong
// Desc		: 4バイトの数を読む（リトルエンディアン）
// Param	: データ
// Return	: 数
//--------------------------------------------------------------------------------------------------
static unsigned long GetLong(const unsigned char *p)
{
	return ((unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24));
}
//--------------------------------------------------------------------------------------------------
// SetExitVector
// Desc		: プログラムが終わったら、ROM の入口（メニュー）に戻るようにする
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
static void SetExitVector(void)
{
	volatile unsigned short *vector;
	unsigned long offset;

	vector = (volatile unsigned short *)EXIT_VECTOR;
	offset = ROM_ENTRY - EXIT_VECTOR;
	vector[0] = (unsigned short)(OPCODE_JR | ((offset >> 16) & 0x03FF));
	vector[1] = (unsigned short)offset;
}
//--------------------------------------------------------------------------------------------------
// discReadInfo
// Desc		: ディスクを調べて、起動できるプログラムの情報を読む
// Param	: 出力先
// Return	: 0=成功、-1=起動できるディスクではない
//--------------------------------------------------------------------------------------------------
int discReadInfo(DISCINFO *info)
{
	unsigned char block[CD_BLOCK_SIZE];
	CDTOC toc;
	unsigned long size;
	unsigned long start;
	long top;
	int i;

	if (cdReadToc(&toc) != 0) {
		return (-1);
	}
	for (info->track = toc.first; info->track <= toc.last; info->track++) {
		if (!toc.isAudio[info->track]) {
			break;
		}
	}
	if (info->track > toc.last) {
		return (-1);
	}
	top = toc.start[info->track] - CD_PREGAP;

	// 登録ブロック。一致しないディスクは、起動しない（作りかけのプログラムは、huzdb で動かす）
	if (cdRead(top, 1, block) != 0) {
		return (-1);
	}
	for (i = 0; i < sizeof(sRegistId); i++) {
		if (block[i] != (unsigned char)sRegistId[i]) {
			return (-1);
		}
	}

	// インフォメーションブロック。起動できない値なら、ゲームのディスクではないとみなす
	if (cdRead(top + 1, 1, block) != 0) {
		return (-1);
	}
	for (i = 0; i < DISC_TITLE_SIZE; i++) {
		info->title[i] = (char)block[INFO_TITLE + i];
	}
	info->title[DISC_TITLE_SIZE] = 0;

	start = GetLong(&block[INFO_START]);
	size = GetLong(&block[INFO_BLOCKS]);
	info->address = GetLong(&block[INFO_ADDRESS]);
	info->entry = GetLong(&block[INFO_ENTRY]);
	if ((start < 2) || (start > CD_BLOCK_MAX) || (size == 0) || (size > (LOAD_TOP - LOAD_BOTTOM) / CD_BLOCK_SIZE)) {
		return (-1);
	}
	info->block = top + (long)start;
	info->blocks = (long)size;
	size *= CD_BLOCK_SIZE;
	if ((info->address < LOAD_BOTTOM) || (info->address > LOAD_TOP - size)
		|| (info->entry < info->address) || (info->entry >= info->address + size) || ((info->entry & 1) != 0)) {
		return (-1);
	}
	return (0);
}
//--------------------------------------------------------------------------------------------------
// discLoad
// Desc		: プログラムを、主メモリに読み込む
// Param	: 情報
// Return	: 0=成功
//--------------------------------------------------------------------------------------------------
int discLoad(const DISCINFO *info)
{
	return (cdRead(info->block, info->blocks, (unsigned char *)info->address));
}
//--------------------------------------------------------------------------------------------------
// discRun
// Desc		: 読み込んだプログラムを始める。終わったら、メニューに戻る。画面や音は、先に片付けておくこと
// Param	: 情報
// Return	: なし（戻らない）
//--------------------------------------------------------------------------------------------------
void discRun(const DISCINFO *info)
{
	// CAUTION: BootInfo の中身は、SYSWORK.H の名前からの推測。blockOffset は、トラックの先頭から起動したので 0 とした

	void (*entry)(void);

	entry = (void (*)(void))info->entry;
	BOOT_INFO->scsiId = CD_ID;
	BOOT_INFO->track = info->track;
	BOOT_INFO->blockOffset = 0;
	BOOT_INFO->exec = (void *)info->entry;
	BOOT_INFO->error = 0;
	SetExitVector();
	entry();

	// 戻ってきたら、ROM の入口からやり直す
	entry = (void (*)(void))ROM_ENTRY;
	entry();
}
