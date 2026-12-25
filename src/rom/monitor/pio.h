//--------------------------------------------------------------------------------------------------
// File		: pio.h
// Desc		: DBPIO（デバッガ・パラレルポート）で、ホストと1バイトずつやり取りする（ボード側）
//
// 出典: レジスタのアドレスは FXGABOAD.WRI 2.3。線の手順は、実機のホスト側ドライバの動きに合わせた
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_PIO_H__
#define	__ROM_PIO_H__

void pioInit(void);
void pioSend(int data);
void pioSendWord(unsigned long data);
int pioRecv(void);
unsigned long pioRecvWord(void);

#endif	// __ROM_PIO_H__
