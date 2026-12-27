# 21 s of a race song (ATRAC3+, 128 kbit/s stereo) from your own disc image, for together.hpp
#   usage: music.py <game.iso> <music.bin>
import sys
f=open(sys.argv[1],'rb'); f.seek(155854936+8+744*430); open(sys.argv[2],'wb').write(f.read(744*450))
