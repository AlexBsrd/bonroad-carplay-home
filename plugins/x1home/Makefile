NAME       := x1home
# shown at the bottom left of the home: tells that an update was installed
VERSION    := v30
SRCS       := x1home.cpp canbox.cpp homeview.cpp theme.cpp vehicle.cpp config.cpp overlays.cpp icons.cpp carnet.cpp carnetview.cpp ui.cpp
MOC_HDRS   := x1home.h canbox.h homeview.h vehicle.h overlays.h carnet.h carnetview.h
EXTRA_LIBS := -lappmcucommunication -lsysset -lpthread
include ../../sdk/plugin.mk
CXXFLAGS += -DCARSCREEN_VERSION=\"$(VERSION)\"

A := $(ROOT)/assets
# Embedded assets (no rcc on the build host): car pictures, Inter font, French catalogue.
# car_top.png (radar view, made by tools/mkcartop.py) is optional
CAR_TOP := $(wildcard $(A)/home/car_top.png)
# precomputed backgrounds and pre-scaled car (tools/bake.sh), optional: embedded under their file name
BAKED := $(wildcard $(A)/baked/*.jpg $(A)/baked/*.png)
# the 1085 px car photos only until the bake has made the 910 px ones (1.5 MB less in the NVM)
CAR_SRC := $(if $(wildcard $(A)/baked/car_off_910.png),,car_off=$(A)/home/car_off.png car_on=$(A)/home/car_on.png)
$(OUT)/assets_data.h: $(A)/home/car_off.png $(A)/home/car_on.png $(CAR_TOP) $(BAKED) $(wildcard $(A)/fonts/Inter-*.ttf) $(ROOT)/tools/embed.py | $(OUT)
	python3 -I $(ROOT)/tools/embed.py $@ $(CAR_SRC) $(if $(CAR_TOP),car_top=$(CAR_TOP)) \
	    $(foreach f,$(BAKED),$(basename $(notdir $(f)))=$(f)) \
	    inter_light=$(A)/fonts/Inter-Light.ttf inter_regular=$(A)/fonts/Inter-Regular.ttf inter_medium=$(A)/fonts/Inter-Medium.ttf

$(OUT)/fr_carscreen.qm: $(ROOT)/i18n/fr.json $(ROOT)/tools/qmwrite.py | $(OUT)
	python3 -I $(ROOT)/tools/qmwrite.py $< $@

$(OUT)/fr_qm.h: $(OUT)/fr_carscreen.qm $(ROOT)/tools/embed.py
	python3 -I $(ROOT)/tools/embed.py $@ fr_qm=$<

$(OUT)/theme.o: $(OUT)/assets_data.h
$(OUT)/overlays.o: $(OUT)/fr_qm.h

$(OUT)/carnet_seed.h: $(A)/carnet/carnet_initial.csv $(ROOT)/tools/embed.py | $(OUT)
	python3 -I $(ROOT)/tools/embed.py $@ carnet_seed=$<
$(OUT)/carnet.o: $(OUT)/carnet_seed.h
