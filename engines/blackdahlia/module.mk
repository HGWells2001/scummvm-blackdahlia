MODULE := engines/blackdahlia
MODULE_OBJS := ages.o iavf.o metaengine.o panmouse.o

# This engine uses C++14 generic lambdas and aggregate initializers.
# Older ScummVM releases still select C++11 globally; upgrade only our
# translation units and leave newer language modes and other engines alone.
ifneq ($(filter -std=c++11,$(CXXFLAGS)),)
$(addprefix $(MODULE)/,$(MODULE_OBJS)) $(MODULE)/detection.o: private override CXXFLAGS += -std=c++14
else ifneq ($(filter -std=gnu++11,$(CXXFLAGS)),)
$(addprefix $(MODULE)/,$(MODULE_OBJS)) $(MODULE)/detection.o: private override CXXFLAGS += -std=gnu++14
endif

ifeq ($(ENABLE_BLACKDAHLIA), DYNAMIC_PLUGIN)
PLUGIN := 1
endif

include $(srcdir)/rules.mk

DETECT_OBJS += $(MODULE)/detection.o
