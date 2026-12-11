/* The 020+ object includes these helpers at their original code location.
   Earlier CPUs link this object alongside the portable C add routines. */
 .if CPU < 68020
	.text
	.include "mixertables_68k.i"
 .endif
