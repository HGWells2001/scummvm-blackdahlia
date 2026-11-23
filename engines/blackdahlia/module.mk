MODULE := engines/blackdahlia
MODULE_OBJS := ages.o iavf.o metaengine.o panmouse.o

ifeq ($(ENABLE_BLACKDAHLIA), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

include $(srcdir)/rules.mk

DETECT_OBJS += $(MODULE)/detection.o
