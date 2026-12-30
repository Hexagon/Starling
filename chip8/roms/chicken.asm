; Chicken: catch the corn. Keys 7 and 9 move.
; V5 chicken x, V6/V7 corn x/y, V8 score, V9 lives
start:
  CLS
  LD V5, 28
  LD V8, 0
  LD V9, 5
  CALL drawhen
  CALL drawscore
  CALL drawlives
  CALL newcorn
main:
  LD V0, 3
  LD DT, V0
  LD V0, 7
  SKNP V0
  CALL left
  LD V0, 9
  SKNP V0
  CALL right
  CALL step
  SNE V9, 0
  JP over
wait:
  LD V0, DT
  SE V0, 0
  JP wait
  JP main

left:
  SNE V5, 0
  RET
  CALL drawhen
  ADD V5, 0xFE
  JP drawhen
right:
  SNE V5, 56
  RET
  CALL drawhen
  ADD V5, 2
  JP drawhen

step:
  CALL drawcorn
  ADD V7, 1
  CALL drawcorn
  SNE VF, 1
  JP caught
  SE V7, 29
  RET
  CALL drawcorn
  CALL drawlives
  ADD V9, 0xFF
  CALL drawlives
  LD V0, 12
  LD ST, V0
  JP newcorn
caught:
  CALL drawcorn
  CALL drawscore
  ADD V8, 1
  CALL drawscore
  LD V0, 3
  LD ST, V0
  JP newcorn

newcorn:
  RND V6, 0x3C
  LD V7, 6
drawcorn:
  LD I, corn
  DRW V6, V7, 3
  RET
drawhen:
  LD I, hen
  LD V1, 25
  DRW V5, V1, 7
  RET
drawlives:
  LD V3, 59
  LD V4, 0
  LD F, V9
  DRW V3, V4, 5
  RET
drawscore:
  LD I, digits
  LD B, V8
  LD V2, [I]
  LD V3, 0
  LD V4, 0
  LD F, V0
  DRW V3, V4, 5
  LD V3, 5
  LD F, V1
  DRW V3, V4, 5
  LD V3, 10
  LD F, V2
  DRW V3, V4, 5
  RET

over:
  LD I, end1
  LD V0, 24
  LD V1, 12
  DRW V0, V1, 5
  LD I, end2
  LD V0, 32
  DRW V0, V1, 5
  LD V0, 60        ; keys that are still held do not count
  LD DT, V0
pause:
  LD V0, DT
  SE V0, 0
  JP pause
  LD V0, K
  JP start

hen:    DB 0x0C, 0x0E, 0x8C, 0xFC, 0xFC, 0x78, 0x28
corn:   DB 0x40, 0xE0, 0x40
end1:   DB 0xEE, 0x8A, 0xEA, 0x8A, 0xEA   ; EN
end2:   DB 0xC0, 0xA0, 0xA0, 0xA0, 0xC0   ; D
digits: DB 0, 0, 0
