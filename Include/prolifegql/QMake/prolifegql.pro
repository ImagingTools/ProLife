TARGET = prolifegql

include($(ACFDIR)/Config/QMake/StaticConfig.pri)
include($(ACFDIR)/Config/QMake/AcfQt.pri)
include($(IMTCOREDIR)/Config/QMake/ImtCore.pri)

LIBS += -L$(IMTCOREDIR)/Lib/$$COMPILER_DIR -limtguigql -limtbase -limtauth -limtaccount -limtgui -limtwidgets -limtlic -limtdb
LIBS += -L$(PROLIFEDIR)/Lib/$$COMPILER_DIR -lprolifesdl -lprolifedata

