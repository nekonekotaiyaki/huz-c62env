//--------------------------------------------------------------------------------------------------
// File		: pad.c
// Desc		: ROM のパッド入力（K-PORT の1つ目の口）
//
// 割り込みは使わない。1フレームに1回、前のフレームに頼んだ転送の結果を読んで、次の転送を頼む
//--------------------------------------------------------------------------------------------------
#include "pad.h"

#define	KPORT_CR		(*(volatile unsigned short *)0x80000000)	// 読むと SR
#define	KPORT_DATAL		(*(volatile unsigned short *)0x80000040)
#define	KPORT_DATAH		(*(volatile unsigned short *)0x80000042)

#define	KPORT_CR_TRG	(0x0001)	// 転送を頼む
#define	KPORT_CR_IOS	(0x0004)	// 入力
#define	KPORT_SR_END	(0x0008)	// 転送が終わった。データの下位を読むと消える
#define	KPORT_SIG_MASK	(0xF000)	// つながっているものの種類（データの上位の、さらに上位4ビット）
#define	KPORT_SIG_PAD	(0xF000)	// 標準のパッド

static unsigned short sNow;			// 押されているボタン
static unsigned short sTrigger;		// 今のフレームで、新しく押されたボタン

//--------------------------------------------------------------------------------------------------
// padInit
// Desc		: パッドを使えるようにする
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void padInit(void)
{
	// 最初に押されていたボタンは、新しく押したことにしない
	sNow = 0xFFFF;
	sTrigger = 0;
	KPORT_CR = KPORT_CR_TRG | KPORT_CR_IOS;
}
//--------------------------------------------------------------------------------------------------
// padUpdate
// Desc		: パッドを読む。1フレームに1回呼ぶ
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void padUpdate(void)
{
	int high;
	int low;

	sTrigger = 0;
	if ((KPORT_CR & KPORT_SR_END) == 0) {
		return;
	}
	high = KPORT_DATAH;
	low = KPORT_DATAL;
	if ((high & KPORT_SIG_MASK) == KPORT_SIG_PAD) {
		sTrigger = low & ~sNow;
		sNow = low;
	}
	KPORT_CR = KPORT_CR_TRG | KPORT_CR_IOS;
}
//--------------------------------------------------------------------------------------------------
// padTrigger
// Desc		: 今のフレームで、新しく押されたボタンを返す
// Param	: なし
// Return	: ボタン（PAD_*）
//--------------------------------------------------------------------------------------------------
int padTrigger(void)
{
	return (sTrigger);
}
