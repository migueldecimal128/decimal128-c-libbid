// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128CONSTANTS_H
#define DECIMAL128C_CORE_D128CONSTANTS_H

// ASCII byte constants used by the parse, print and codec text paths. The names
// (ascii_*) are the same in every port, so the case-sensitive A/a distinction
// survives. Powers of ten are not here: every power is read through the
// pow10_128_dw0/pow10_128_dw1 dword surface of the Primitive tables.
//
//     0 1 2 3 4 5 6 7 8 9 A B C D E F
// 2  SP ! " # $ % & ' ( ) * + , - . /
// 3   0 1 2 3 4 5 6 7 8 9 : ; < = > ?
// 4   @ A B C D E F G H I J K L M N O
// 5   P Q R S T U V W X Y Z [ \ ] ^ _
// 6   ` a b c d e f g h i j k l m n o
// 7   p q r s t u v w x y z { | } ~ DEL
//
// In C: these are #defines, not an enum, so the lowercase names survive (an
// ASCII_A / ASCII_a SCREAMING_SNAKE pair would be needlessly error-prone).

#define ascii_minus   0x2D
#define ascii_plus    0x2B
#define ascii_dot     0x2E
#define ascii_underbar 0x5F
#define ascii_lParen  0x28
#define ascii_rParen  0x29
#define ascii_lSquare 0x5B
#define ascii_rSquare 0x5D
#define ascii_lCurly  0x7B
#define ascii_rCurly  0x7D
#define ascii_lAngle  0x3C
#define ascii_rAngle  0x3E

#define ascii_0 0x30
#define ascii_1 0x31
#define ascii_2 0x32
#define ascii_3 0x33
#define ascii_4 0x34
#define ascii_5 0x35
#define ascii_6 0x36
#define ascii_7 0x37
#define ascii_8 0x38
#define ascii_9 0x39

#define ascii_A 0x41
#define ascii_B 0x42
#define ascii_C 0x43
#define ascii_D 0x44
#define ascii_E 0x45
#define ascii_F 0x46
#define ascii_G 0x47
#define ascii_H 0x48
#define ascii_I 0x49
#define ascii_J 0x4A
#define ascii_K 0x4B
#define ascii_L 0x4C
#define ascii_M 0x4D
#define ascii_N 0x4E
#define ascii_O 0x4F
#define ascii_P 0x50
#define ascii_Q 0x51
#define ascii_R 0x52
#define ascii_S 0x53
#define ascii_T 0x54
#define ascii_U 0x55
#define ascii_V 0x56
#define ascii_W 0x57
#define ascii_X 0x58
#define ascii_Y 0x59
#define ascii_Z 0x5A

#define ascii_a 0x61
#define ascii_b 0x62
#define ascii_c 0x63
#define ascii_d 0x64
#define ascii_e 0x65
#define ascii_f 0x66
#define ascii_g 0x67
#define ascii_h 0x68
#define ascii_i 0x69
#define ascii_j 0x6A
#define ascii_k 0x6B
#define ascii_l 0x6C
#define ascii_m 0x6D
#define ascii_n 0x6E
#define ascii_o 0x6F
#define ascii_p 0x70
#define ascii_q 0x71
#define ascii_r 0x72
#define ascii_s 0x73
#define ascii_t 0x74
#define ascii_u 0x75
#define ascii_v 0x76
#define ascii_w 0x77
#define ascii_x 0x78
#define ascii_y 0x79
#define ascii_z 0x7A

#endif
