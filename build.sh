#!/bin/bash


# 清理旧的构建目录（确保干净的构建环境）
rm -rf build

if [ ! -d "build" ]; then
    mkdir build
    echo "✅ 已创建构建目录"
fi

cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake

cd build

if command -v nproc &> /dev/null; then
    JOBS=$(nproc)                    # Linux 系统使用 nproc
elif command -v sysctl &> /dev/null; then
    JOBS=$(sysctl -n hw.ncpu)        # macOS 系统使用 sysctl
else
    JOBS=1                           # 默认使用 1 个并行任务, 并发云服务器内存不够会oom
fi

# 使用 make 编译，-j 参数指定并行任务数
make -j$JOBS