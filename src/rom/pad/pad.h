//--------------------------------------------------------------------------------------------------
// File		: pad.h
// Desc		: ROM のパッド入力（K-PORT の1つ目の口）
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_PAD_H__
#define	__ROM_PAD_H__

// ボタン。パッドのデータのビット位置（FXGABOAD.WRI 2.5）
#define	PAD_1			(0x0001)
#define	PAD_2			(0x0002)
#define	PAD_SELECT		(0x0040)
#define	PAD_RUN			(0x0080)
#define	PAD_UP			(0x0100)
#define	PAD_RIGHT		(0x0200)
#define	PAD_DOWN		(0x0400)
#define	PAD_LEFT		(0x0800)

void padInit(void);
void padExit(void);
void padUpdate(void);
int padTrigger(void);
int padRepeat(void);

#endif	// __ROM_PAD_H__
