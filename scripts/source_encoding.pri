# Repository C/C++ files are GBK without BOM. Qt and generated files stay UTF-8.
ENCODING_REPO = $$clean_path($$PWD/..)
ENCODING_OUTPUT = $$OUT_PWD/utf8-source
ENCODING_PROJECT = $$dirname(_PRO_FILE_)
ENCODING_COMMAND = python $$shell_quote($$PWD/prepare_sources.py) --repo $$shell_quote($$ENCODING_REPO) --output $$shell_quote($$ENCODING_OUTPUT)
!system($$ENCODING_COMMAND): error(GBK source preparation failed)
ENCODED_SOURCES =
for(entry, SOURCES) {
    absolute = $$absolute_path($$entry, $$ENCODING_PROJECT)
    relative = $$relative_path($$absolute, $$ENCODING_REPO)
    DISTFILES += $$absolute
    ENCODED_SOURCES += $$ENCODING_OUTPUT/$$relative
}
ENCODED_HEADERS =
for(entry, HEADERS) {
    absolute = $$absolute_path($$entry, $$ENCODING_PROJECT)
    relative = $$relative_path($$absolute, $$ENCODING_REPO)
    DISTFILES += $$absolute
    ENCODED_HEADERS += $$ENCODING_OUTPUT/$$relative
}
SOURCES = $$ENCODED_SOURCES
HEADERS = $$ENCODED_HEADERS
INCLUDEPATH = $$ENCODING_OUTPUT $$ENCODING_OUTPUT/tests $$INCLUDEPATH

# Explicit make rules update build copies before compiler/moc dependencies are checked.
ENCODING_ALL = $$files($$ENCODING_REPO/src/*.cpp, true) $$files($$ENCODING_REPO/src/*.h, true) $$files($$ENCODING_REPO/src/*.hpp, true) $$files($$ENCODING_REPO/src/*.c, true) $$files($$ENCODING_REPO/tests/*.cpp) $$files($$ENCODING_REPO/tests/*.h) $$ENCODING_REPO/main.cpp
ENCODING_INDEX = 0
for(original, ENCODING_ALL) {
    ENCODING_INDEX = $$num_add($$ENCODING_INDEX, 1)
    relative = $$relative_path($$original, $$ENCODING_REPO)
    key = encoding_file_$${ENCODING_INDEX}
    eval($${key}.target = utf8-source/$$relative)
    eval($${key}.depends = $$original $$ENCODING_REPO/scripts/prepare_sources.py)
    eval($${key}.commands = $$ENCODING_COMMAND --file $$shell_quote($$relative))
    QMAKE_EXTRA_TARGETS += $$key
}
