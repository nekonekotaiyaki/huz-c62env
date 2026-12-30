//--------------------------------------------------------------------------------------------------
// File		: sprite.h
// Desc		: メニューのスプライトの絵の番号（assets/menu/sprite.bmp）
//
// 絵は 32 × 32 ドット。横32ドットの列ごとに、上から下へ並ぶ
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_SPRITE_H__
#define	__ROM_SPRITE_H__

#include "video.h"

#define	SPRITE_NO(col, row)	(((col) * 16) + ((row) * 4))

#define	SPRITE_STATION_GAME	SPRITE_NO(0, 0)
#define	SPRITE_STATION_CD	SPRITE_NO(2, 0)
#define	SPRITE_STATION_FILES	SPRITE_NO(1, 3)
#define	SPRITE_STATION_LIT	SPRITE_NO(1, 0)		// 明かりがついた駅（ほかの駅の絵に足す）
#define	SPRITE_PAW			SPRITE_NO(0, 1)
#define	SPRITE_LOCO_0		SPRITE_NO(1, 1)		// 機関車。0 から順に、上を向いていく
#define	SPRITE_LOCO_1		SPRITE_NO(2, 1)
#define	SPRITE_LOCO_2		SPRITE_NO(3, 1)
#define	SPRITE_LOCO_3		SPRITE_NO(0, 2)
#define	SPRITE_LOCO_4		SPRITE_NO(1, 2)
#define	SPRITE_LOCO_5		SPRITE_NO(2, 2)
#define	SPRITE_SMOKE_0		SPRITE_NO(3, 2)		// 煙（小）
#define	SPRITE_SMOKE_1		SPRITE_NO(0, 3)		// 煙（大）

#define	SPRITE_ATTR			(VIDEO_SPR_FRONT | VIDEO_SPR_W32 | VIDEO_SPR_H32)

#endif	// __ROM_SPRITE_H__
