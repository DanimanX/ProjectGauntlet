# Writes a SPIR-V binary as a C array: cmake -DIN=x.spv -DOUT=x_spv.h -DNAME=x_spv -P embed_spv.cmake
file(READ ${IN} hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," arr "${hex}")
file(WRITE ${OUT} "/* generated from ${IN} */\nstatic const unsigned char ${NAME}[] = {${arr}};\n")
