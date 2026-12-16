# Common rules to build an activity plugin for the head unit.
# A plugin Makefile sets NAME, SRCS, MOC_HDRS (and optionally RES) then includes this file.

ROOT   := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
SDK    := $(ROOT)/sdk
QT     := $(SDK)/qt/qtbase
SYS    := $(SDK)/sysroot
MOC    := $(SDK)/bin/moc-5.3.2
OUT    := $(ROOT)/build/$(NAME)

CXX    := arm-linux-gnueabihf-g++
# armv7-a / VFPv3 / hard-float, like the stock libraries (GCC 9.2, Qt 5.3.2)
ARCH   := -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -mthumb
QTINC  := -I$(SDK)/qtcfg-arm -I$(QT)/include \
          $(foreach m,QtCore QtGui QtWidgets,-I$(QT)/include/$(m))
CXXFLAGS := $(ARCH) -std=gnu++11 -O2 -fPIC -fvisibility=hidden -Wall -Wno-deprecated-copy \
          -fno-delete-null-pointer-checks -D_GLIBCXX_USE_CXX11_ABI=1 \
          -DQT_NO_DEBUG -DQT_PLUGIN -DQT_SHARED -DQT_CORE_LIB -DQT_GUI_LIB -DQT_WIDGETS_LIB \
          $(QTINC) -I$(SDK)/include -I$(OUT)
# Link against the device libraries only (no libs from the build host).
LDFLAGS := $(ARCH) -shared -Wl,--no-undefined -Wl,-z,defs \
          -L$(SYS)/qtlib -L$(SYS)/application/lib -L$(SYS)/lib \
          -Wl,-rpath-link,$(SYS)/qtlib:$(SYS)/application/lib:$(SYS)/lib:$(SYS)/sdklib
LIBS   := -lappframework -lQt5Widgets -lQt5Gui -lQt5Core $(EXTRA_LIBS)

OBJS   := $(SRCS:%.cpp=$(OUT)/%.o)
MOCS   := $(MOC_HDRS:%.h=$(OUT)/%.moc)
TARGET := $(OUT)/lib$(NAME).so

all: $(TARGET) check

$(OUT)/%.moc: %.h | $(OUT)
	$(MOC) $(SDK)/include/spappframework/activity.h $< > $@.tmp && mv $@.tmp $@

$(OUT)/%.o: %.cpp $(MOCS) | $(OUT)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LIBS)

$(OUT):
	mkdir -p $@

# Refuse binaries needing newer glibc/libstdc++ than the device (2.30 / 3.4.28),
# and source constructs that break on the device's Qt 5.3.2 built with GCC 9:
#  - foreach/Q_FOREACH: with GCC >= 9, `continue` inside Qt 5.3's macro ends the whole loop.
#  - QPixmap: the vendor Qt's QPixmap is 24 bytes (headers say 16) -> heap corruption.
check: $(TARGET)
	@if grep -nE '\b(foreach|Q_FOREACH)\b' $(SRCS) $(MOC_HDRS); then \
	    echo "check FAILED: foreach is broken with Qt 5.3 + GCC 9 (use range-for)"; exit 1; fi
	@python3 -I $(ROOT)/tools/check_abi.py $(TARGET)

clean:
	rm -rf $(OUT)

.PHONY: all check clean
