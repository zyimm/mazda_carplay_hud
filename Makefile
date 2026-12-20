CXX = arm-linux-gnueabihf-g++
STRIP = arm-linux-gnueabihf-strip
READELF = arm-linux-gnueabihf-readelf

SVP_LIB_DIR = ~/KD5J-31-042.1__20200410/svp/lib # 原始 SVP 库目录 根据实际情况修改

CXXFLAGS = -march=armv7-a -mfpu=neon -mfloat-abi=hard -O2 -Wall -fPIC -std=c++11 \
           -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
           -U_TIME_BITS -D_TIME_BITS=32 -D_FILE_OFFSET_BITS=32

LDFLAGS = -shared -L$(SVP_LIB_DIR) -Wl,-rpath=/svp/lib \
          -Wl,--allow-shlib-undefined \
          -lremote -ldl -lpthread \
          -static-libstdc++ -static-libgcc

TARGET = libiap2_hud_hook.so

all: $(TARGET)

$(TARGET): src/iap2_hook_main.cpp src/iap2_nav_parser.h src/mazda_hud_rmt.h src/usb_logger.h
	$(CXX) $(CXXFLAGS) src/iap2_hook_main.cpp -o $(TARGET) $(LDFLAGS)
	$(STRIP) $(TARGET)
	@echo "=== 验证 GLIBC 依赖版本 (必须 <= 2.21) ==="
	@$(READELF) -V $(TARGET) | grep "Name: GLIBC_" | sort -u

clean:
	rm -f $(TARGET)
