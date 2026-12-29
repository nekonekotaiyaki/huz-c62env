//--------------------------------------------------------------------------------------------------
// File		: scsi.h
// Desc		: SCSI のコマンドの送受信（HuC6272）
//--------------------------------------------------------------------------------------------------
#ifndef	__ROM_SCSI_H__
#define	__ROM_SCSI_H__

#define	SCSI_GOOD		(0x00)		// 正常に終わった
#define	SCSI_ERROR		(-1)		// 相手がいない、または途中で応答がなくなった

void scsiInit(void);
int scsiCommand(int id, const unsigned char *cdb, unsigned char *data, long size);

#endif	// __ROM_SCSI_H__
