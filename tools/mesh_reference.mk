# Included after an older checkout's Makefile by tools/mesh_reference_compare.sh: links the manifest program
# against that checkout's headless objects, built with the current toolchain.
build/mesh_reference: $(HEADLESS_OBJS) build/obj/tests/mesh_reference.o
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
