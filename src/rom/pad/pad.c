//--------------------------------------------------------------------------------------------------
// File		: pad.c
// Desc		: ROM のパッド入力（K-PORT の1つ目の口）
//
// 割り込みは使わない。1フレームに1回、前のフレームに頼んだ転送の結果を読んで、次の転送を頼む
//--------------------------------------------------------------------------------------------------
#include "pad.h"
#include "io.h"

#define	KPORT_CR		REG16(0x00)		// 読むと SR
#define	KPORT_DATAL		REG16(0x40)
#define	KPORT_DATAH		REG16(0x42)

#define	KPORT_CR_TRG	(0x0001)	// 転送を頼む
#define	KPORT_CR_IOS	(0x0004)	// 入力
#define	KPORT_SR_END	(0x0008)	// 転送が終わった。データの下位を読むと消える
#define	KPORT_WAIT		(100000)	// 転送が終わるのを待つ回数の上限
#define	KPORT_SIG_MASK	(0xF000)	// つながっているものの種類（データの上位の、さらに上位4ビット）
#define	KPORT_SIG_PAD	(0xF000)	// 標準のパッド

#define	REPEAT_START	(24)		// 押し続けたとき、くり返しが始まるまでのフレーム数
#define	REPEAT_STEP		(4)			// くり返す間隔

static unsigned short sNow;			// 押されているボタン
static unsigned short sTrigger;		// 今のフレームで、新しく押されたボタン
static unsigned short sRepeat;		// 今のフレームで、新しく押されたか、くり返しの順番が来たボタン
static unsigned short sHold;		// 同じボタンが続いているフレーム数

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
	sRepeat = 0;
	sHold = 0;
	KPORT_CR = KPORT_CR_TRG | KPORT_CR_IOS;
}
//--------------------------------------------------------------------------------------------------
// padExit
// Desc		: パッドの転送を終わらせる。ほかのプログラムを始める前に呼ぶ
// Param	: なし
// Return	: なし
//--------------------------------------------------------------------------------------------------
void padExit(void)
{
	int i;

	// 頼んである転送が終わるのを待つ。データを読むと、終わったという知らせも消える
	for (i = 0; i < KPORT_WAIT; i++) {
		if ((KPORT_CR & KPORT_SR_END) != 0) {
			break;
		}
	}
	(void)KPORT_DATAL;
	KPORT_CR = 0;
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
	sRepeat = 0;
	if ((KPORT_CR & KPORT_SR_END) == 0) {
		return;
	}
	high = KPORT_DATAH;
	low = KPORT_DATAL;
	if ((high & KPORT_SIG_MASK) == KPORT_SIG_PAD) {
		sTrigger = low & ~sNow;
		sRepeat = sTrigger;
		sHold = (low == sNow) ? (sHold + 1) : 0;
		if (sHold >= REPEAT_START) {
			sHold -= REPEAT_STEP;
			sRepeat = low;
		}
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
//--------------------------------------------------------------------------------------------------
// padRepeat
// Desc		: 今のフレームで、新しく押されたボタンを返す。押し続けると、くり返し返す
// Param	: なし
// Return	: ボタン（PAD_*）
//--------------------------------------------------------------------------------------------------
int padRepeat(void)
{
	return (sRepeat);
}
