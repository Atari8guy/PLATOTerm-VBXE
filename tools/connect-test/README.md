Host test for src/connect.c with a fake FujiNet AppKey store and scripted keys:

    gcc -funsigned-char -I inc -include stdlib.h -o t mock.c ../../platoterm/src/connect.c && ./t
