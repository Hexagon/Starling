; Opcode test. Shows OK, or the number of the first test that fails.
; Made for this emulator, for the settings without `vip`.
  LD VE, 1
  LD V0, 200
  ADD V0, 100
  SE V0, 44
  JP bad
  LD VE, 2
  LD V0, 0xCA
  LD V2, 0x5C
  OR V0, V2
  SE V0, 222
  JP bad
  LD VE, 3
  LD V0, 0xCA
  LD V2, 0x5C
  AND V0, V2
  SE V0, 72
  JP bad
  LD VE, 4
  LD V0, 0xCA
  LD V2, 0x5C
  XOR V0, V2
  SE V0, 150
  JP bad
  LD VE, 5
  LD V0, 200
  LD V2, 100
  ADD V0, V2
  LD V1, VF
  SE V0, 44
  JP bad
  SE V1, 1
  JP bad
  LD VE, 6
  LD V0, 20
  LD V2, 100
  ADD V0, V2
  LD V1, VF
  SE V0, 120
  JP bad
  SE V1, 0
  JP bad
  LD VE, 7
  LD V0, 20
  LD V2, 100
  SUB V0, V2
  LD V1, VF
  SE V0, 176
  JP bad
  SE V1, 0
  JP bad
  LD VE, 8
  LD V0, 100
  LD V2, 100
  SUB V0, V2
  LD V1, VF
  SE V0, 0
  JP bad
  SE V1, 1
  JP bad
  LD VE, 9
  LD V0, 20
  LD V2, 100
  SUBN V0, V2
  LD V1, VF
  SE V0, 80
  JP bad
  SE V1, 1
  JP bad
  LD VE, 10
  LD V0, 0x81
  SHR V0, V0
  LD V1, VF
  SE V0, 64
  JP bad
  SE V1, 1
  JP bad
  LD VE, 11
  LD V0, 0x81
  SHL V0, V0
  LD V1, VF
  SE V0, 2
  JP bad
  SE V1, 1
  JP bad
  LD VE, 12
  LD VF, 200
  LD V2, 100
  ADD VF, V2
  LD V0, VF
  SE V0, 1
  JP bad
  LD VE, 13
  LD V0, 5
  LD V2, 5
  SE V0, V2
  LD V0, 9
  SE V0, 5
  JP bad
  LD VE, 14
  LD V0, 5
  LD V2, 6
  SNE V0, V2
  LD V0, 9
  SE V0, 5
  JP bad
  LD VE, 15
  LD V0, 5
  SE V0, 5
  LD V0, 9
  SNE V0, 6
  LD V0, 7
  SE V0, 5
  JP bad
  LD VE, 16
  LD V0, 254
  LD I, buf
  LD B, V0
  LD V2, [I]
  SE V0, 2
  JP bad
  SE V1, 5
  JP bad
  LD VE, 17
  LD V0, 254
  LD I, buf
  LD B, V0
  LD V2, [I]
  LD V0, V2
  SE V0, 4
  JP bad
  LD VE, 18
  LD V0, 11
  LD V1, 22
  LD I, buf
  LD [I], V1
  LD V0, 0
  LD V1, 0
  LD I, buf
  LD V1, [I]
  SE V0, 11
  JP bad
  SE V1, 22
  JP bad
  LD VE, 19
  LD V0, 11
  LD V1, 22
  LD I, buf
  LD [I], V1
  LD V2, 1
  LD I, buf
  ADD I, V2
  LD V0, [I]
  SE V0, 22
  JP bad
  LD VE, 20
  LD V0, 33
  LD DT, V0
  LD V0, 0
  LD V0, DT
  SHR V0, V0
  SHR V0, V0
  SHR V0, V0
  SE V0, 4
  JP bad
  LD VE, 21
  CALL sub1
  SE V0, 77
  JP bad
  LD VE, 22
  LD V0, 2
  JP V0, jump
jump: LD V0, 1
  LD V0, 0x55
  SE V0, 85
  JP bad
  LD VE, 23
  RND V0, 0x0F
  LD V2, 0xF0
  AND V0, V2
  SE V0, 0
  JP bad
  LD VE, 24
  LD V0, 14
  SKNP V0
  LD V0, 1
  SE V0, 14
  JP bad
  LD VE, 25
  LD V0, 14
  SKP V0
  LD V0, 1
  SE V0, 1
  JP bad
  LD VE, 26
  CLS
  LD V3, 62
  LD V4, 30
  LD I, box
  DRW V3, V4, 4
  LD V0, VF
  DRW V3, V4, 4
  LD V1, VF
  SE V0, 0
  JP bad
  SE V1, 1
  JP bad
  LD VE, 27
  CLS
  LD V3, 62
  LD V4, 0
  LD I, box
  DRW V3, V4, 1
  LD V3, 0
  DRW V3, V4, 1
  LD V0, VF
  SE V0, 0
  JP bad
  LD VE, 28
  CLS
  LD V3, 66
  LD V4, 33
  LD I, box
  DRW V3, V4, 1
  LD V3, 2
  LD V4, 1
  DRW V3, V4, 1
  LD V0, VF
  SE V0, 1
  JP bad
  CLS
  LD I, ok
  LD V0, 28
  LD V1, 13
  DRW V0, V1, 5
end: JP end
bad:
  CLS
  LD I, buf
  LD B, VE
  LD V2, [I]
  LD V3, 26
  LD V4, 13
  LD F, V1
  DRW V3, V4, 5
  LD V3, 31
  LD F, V2
  DRW V3, V4, 5
end2: JP end2
sub1:
  LD V0, 77
  RET
ok:  DB 0xEA, 0xAA, 0xAC, 0xAA, 0xEA
box: DB 0xFF, 0xFF, 0xFF, 0xFF
buf: DB 0, 0, 0
