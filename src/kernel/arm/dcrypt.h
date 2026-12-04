/* Encrypted partitions (#584): dcrypt.c, for disk.c and drvlib.c. */
_PROTOTYPE( void dc_reset, (void)					);
_PROTOTYPE( void dc_ptype, (int minor, int sysind, struct device *dv)	);
_PROTOTYPE( int dc_crypted, (int minor)					);
_PROTOTYPE( int dc_gate, (int minor)					);
_PROTOTYPE( int dc_sectors, (int minor, int enc, unsigned long rel,
			unsigned long base, u8_t *buf, unsigned n)	);
_PROTOTYPE( void dc_open, (int minor, struct device *dv)		);
_PROTOTYPE( int dc_ioctl, (message *m_ptr, int minor, struct device *dv) );
