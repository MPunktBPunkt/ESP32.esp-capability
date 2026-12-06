Layer | Reference | ESP32 | Result
---|---|---|---
DSSS | Table 21, 16 rows, c0 first | phy170 chip_table | PASS
FCS | 2f41 | 2f41 | PASS
FCS example | 0010011110011110 | 0010011110011110 | PASS
PSDU | 02007e412f | 02007e412f | PASS
PHR | 00000000a70502007e412f | 00000000a70502007e412f | PASS
symbols | [0, 0, 0, 0, 0, 0, 0, 0, 7, 10, 5, 0] | [0, 0, 0, 0, 0, 0, 0, 0, 7, 10, 5, 0] | PASS
O-QPSK | Tc delay, half-sine, amp 400, max |diff| 0.000 | phy170 samples 14336 sha 9534abacb30058ab | PASS
Half-chip | standard delay is Tc, not Tc/2 | Tc/2 differs from phy170 by 306.1 | PASS
IQ packing | 9534abacb30058ab1af73b72af8519990970caa0c56351c5158940fbd2e28871 | 9534abacb30058ab1af73b72af8519990970caa0c56351c5158940fbd2e28871 | PASS
Sample timing | 20 samples/chip at 40 MS/s, 704 chips | phy170 chips 704 samples 14336 | PASS
