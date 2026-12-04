#---------------------------------------------------------------------------------
# Poly Police - PS3 build (PSL1GHT). Based on the PSL1GHT sample Makefiles.
#   make        -> polypolice.self
#   make pkg    -> polypolice.pkg (install with Package Manager on HEN/CFW)
# Shaders: if shaders/compiled/*.vpo|*.fpo exist (made by CI), they are used as-is;
# otherwise cgcomp (needs the NVIDIA Cg toolkit) compiles shaders/*.vcg|*.fcg.
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	polypolice
BUILD		:=	build
SOURCES		:=	source/core source/game source/render source/platform/ps3
DATA		:=	data
INCLUDES	:=	source
PKGFILES	:=	$(CURDIR)/pkgfiles

ifneq ($(wildcard shaders/compiled/world.vpo),)
SHADERS		:=	shaders/compiled
else
SHADERS		:=	shaders
endif

TITLE		:=	Poly Police
APPID		:=	PPOL00027
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE)
CXXFLAGS	=	$(CFLAGS) -fno-exceptions -fno-rtti
LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

LIBS	:=	-lrsx -lgcm_sys -lio -lsysutil -laudio -lrt -llv2 -lm

LIBDIRS	:=

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir)) \
					$(foreach dir,$(SHADERS),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)
export BUILDDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))
VPOFILES	:=	$(patsubst %.vcg,%.vpo,$(notdir $(wildcard shaders/*.vcg)))
FPOFILES	:=	$(patsubst %.fcg,%.fpo,$(notdir $(wildcard shaders/*.fcg)))

export LD	:=	$(CXX)
export OFILES	:=	$(addsuffix .o,$(BINFILES)) \
					$(addsuffix .o,$(VPOFILES)) \
					$(addsuffix .o,$(FPOFILES)) \
					$(CPPFILES:.cpp=.o) $(CFILES:.c=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib) $(LIBPSL1GHT_LIB)

.PHONY: $(BUILD) clean pkg run

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT)*.pkg

run:
	ps3load $(OUTPUT).self

pkg: $(BUILD) $(OUTPUT).pkg

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES)

# Make sure the embedded shader and sound headers exist before any C++ file is compiled.
$(CPPFILES:.cpp=.o): $(addsuffix .o,$(VPOFILES)) $(addsuffix .o,$(FPOFILES)) $(addsuffix .o,$(BINFILES))

%.bin.o	:	%.bin
	@echo $(notdir $<)
	@$(bin2o)

%.vpo.o	:	%.vpo
	@echo $(notdir $<)
	@$(bin2o)

%.fpo.o	:	%.fpo
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
