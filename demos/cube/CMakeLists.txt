erhi_demo(erhi_cube main.cpp)
target_include_directories(erhi_cube PRIVATE ../math)
erhi_add_shader(erhi_cube NAME Textured SOURCE ../shaders/Textured.slang STAGES vertex=vsMain fragment=fsMain)
