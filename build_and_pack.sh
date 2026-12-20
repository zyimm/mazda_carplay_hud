#!/bin/bash
set -e

FW_DIR="~/KD5J-31-042.1__20200410" # 固件目录 需要根据实际情况修改
PKG_NAME="sv.g5.j71r.carplayhud-1.0.0.pkg" # 安装包名称
FUNC_SCRIPT="${FW_DIR}/svp/etc/func_startstop.sh" # 启动脚本路径
BUILD_DIR="$(pwd)/build" # 编译输出目录
PKG_FILE="${BUILD_DIR}/${PKG_NAME}" # 编译安装包路径

# 1. 交叉编译 libiap2_hud_hook.so
make clean && make

# 2. 生成独立安装包 sv.g5.j71r.carplayhud-1.0.0.pkg
rm -rf pkg_staging # 清理临时目录
mkdir -p pkg_staging/lib pkg_staging/bin
printf '#!/bin/sh\nexit 0\n' > pkg_staging/bin/dummy.sh
chmod +x pkg_staging/bin/dummy.sh
cp libiap2_hud_hook.so pkg_staging/lib/
cp manifest.xml pkg_staging/
cd pkg_staging
tar --format=gnu --owner=0 --group=0 -czvf "../${PKG_NAME}" manifest.xml bin lib
cd ..
rm -rf pkg_staging


mkdir -p "${BUILD_DIR}"

mv "${PKG_NAME}" "${BUILD_DIR}/"
mv libiap2_hud_hook.so "${BUILD_DIR}/"

# 3. 首次运行自动备份原厂镜像与启动脚本
if [ ! -f "${FW_DIR}/app-pkg.bin.orig" ]; then
    cp "${FW_DIR}/app-pkg.bin" "${FW_DIR}/app-pkg.bin.orig"
    cp "${FW_DIR}/app-pkg.bin.md5" "${FW_DIR}/app-pkg.bin.md5.orig"
    cp "${FW_DIR}/svp.bin" "${FW_DIR}/svp.bin.orig"
    cp "${FW_DIR}/svp.bin.md5" "${FW_DIR}/svp.bin.md5.orig"
    cp "${FUNC_SCRIPT}" "${FUNC_SCRIPT}.orig"
fi

# 4. 安全注入 LD_PRELOAD 到 func_startstop.sh (仅针对 ipodservice 且仅当包存在时生效)
cp "${FUNC_SCRIPT}.orig" "${FUNC_SCRIPT}"
sed -i '/# start service/i \	if [ "$service_name" = "ipodservice" ] && [ -f /svp/app/sv.g5.j71r.carplayhud/lib/libiap2_hud_hook.so ]; then\n\t\texport LD_PRELOAD=/svp/app/sv.g5.j71r.carplayhud/lib/libiap2_hud_hook.so\n\tfi\n' "${FUNC_SCRIPT}"
sed -i '/nice -n \$service_prio \$service_cmd &/a \	unset LD_PRELOAD' "${FUNC_SCRIPT}"
chmod +x "${FUNC_SCRIPT}"

# 5. 更新 app-pkg.bin 并计算 MD5
cp "${PKG_FILE}" "${FW_DIR}/app-pkg/"
if ! grep -q "${PKG_NAME}" "${FW_DIR}/app-pkg/install.lst"; then
    echo "${PKG_NAME}" >> "${FW_DIR}/app-pkg/install.lst"
fi
cd "${FW_DIR}/app-pkg"
find . -maxdepth 1 -type f | sort | tar --format=gnu --owner=0 --group=0 -cvf ../app-pkg.bin -T -
cd "${FW_DIR}"
md5sum app-pkg.bin > app-pkg.bin.md5

# 6. 重打包 svp.bin（保持 root 属主与 ./ 前缀）并计算 MD5
cd "${FW_DIR}/svp"
tar --format=gnu --owner=0 --group=0 -czvf ../svp.bin .
cd "${FW_DIR}"
md5sum svp.bin > svp.bin.md5

echo "=== 打包成功！校验摘要如下 ==="
cat app-pkg.bin.md5
cat svp.bin.md5
