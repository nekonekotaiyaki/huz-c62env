//--------------------------------------------------------------------------------------------------
// File		: io.h
// Desc		: I/O のレジスタの読み書き。I/O 空間のイメージ（0x80000000〜）を、主メモリと同じ命令で使う
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_IO_H__
#define	__ROM_IO_H__

#define	REG8(address)		(*(volatile unsigned char *)(0x80000000 + (address)))
#define	REG16(address)		(*(volatile unsigned short *)(0x80000000 + (address)))
#define	REG32(address)		(*(volatile unsigned long *)(0x80000000 + (address)))

// HuC6272。画面（BG）と SCSI で共用する
#define	KING_AR				REG16(0x600)
#define	KING_DRL			REG16(0x604)
#define	KING_DRH			REG16(0x606)
#define	KING_DR				REG32(0x604)

// HuC6230 の PSG の、全体の音量。CD の再生と、デバッガの ROM の起動で共用する
#define	PSG_MAIN_VOLUME		REG8(0x102)

#endif	// __ROM_IO_H__
