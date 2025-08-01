default: run

PROJECT_NAME = baton
BUILD_TYPE = debug

config:
	@cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_BUILD_TYPE=${BUILD_TYPE} -B ./build/${BUILD_TYPE} .

build: FORCE
	cmake --build ./build/${BUILD_TYPE}
	rm -f ./build/compile_commands.json
	ln -s ./${BUILD_TYPE}/compile_commands.json ./build/compile_commands.json
	echo Build complete.

clean:
	rm -rf ./build

# Windows version
run: build
	@./build/${BUILD_TYPE}/${PROJECT_NAME}

FORCE: