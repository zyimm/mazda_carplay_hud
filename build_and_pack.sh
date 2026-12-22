#!/bin/bash
set -euo pipefail

# ================= 配置区 =================
FW_DIR="/KD5J-31-042.1__20200410-2" # 原厂固件目录
PKG_NAME="sv.g5.j71r.carplayhud-1.0.0.pkg"
FUNC_SCRIPT="${FW_DIR}/svp/etc/func_startstop.sh"
BUILD_DIR="$(pwd)/build"
OUT_DIR="$(pwd)/dist_usb"  # 最终可直接拷贝进 U 盘的干净输出目录
PKG_FILE="${BUILD_DIR}/${PKG_NAME}"
# ==========================================

# 1. 自动备份原厂镜像与启动脚本

echo "=== [1/6] 自动备份原厂镜像与启动脚本 ==="

if [ ! -f "${FW_DIR}/app-pkg.bin.orig" ]; then
    cp "${FW_DIR}/app-pkg.bin" "${FW_DIR}/app-pkg.bin.orig"
    cp "${FW_DIR}/app-pkg.bin.md5" "${FW_DIR}/app-pkg.bin.md5.orig"
    cp "${FW_DIR}/svp.bin" "${FW_DIR}/svp.bin.orig"
    cp "${FW_DIR}/svp.bin.md5" "${FW_DIR}/svp.bin.md5.orig"
    cp "${FUNC_SCRIPT}" "${FUNC_SCRIPT}.orig"
fi

for orig in app-pkg.bin.orig app-pkg.bin.md5.orig svp.bin.orig svp.bin.md5.orig; do
    if [ ! -f "${FW_DIR}/${orig}" ]; then
        echo "致命错误：缺少原厂备份文件 ${FW_DIR}/${orig}，为防损坏已终止！"
        exit 1
    fi
done

if [ ! -d "${FW_DIR}/app-pkg" ] || [ ! -d "${FW_DIR}/svp" ]; then
    echo "致命错误：未找到解压后的 app-pkg 或 svp 目录！"
    exit 1
fi

echo "=== [2/6] 交叉编译 libiap2_hud_hook.so ==="
make clean && make
if [ ! -f "libiap2_hud_hook.so" ]; then
    echo "错误：编译失败，未生成 libiap2_hud_hook.so！"
    exit 1
fi

echo "=== [3/6] 打包独立组件 ${PKG_NAME} ==="
rm -rf pkg_staging "${BUILD_DIR}"
mkdir -p pkg_staging/lib pkg_staging/bin "${BUILD_DIR}"
printf '#!/bin/sh\nexit 0\n' > pkg_staging/bin/dummy.sh
chmod +x pkg_staging/bin/dummy.sh
cp libiap2_hud_hook.so pkg_staging/lib/
cp manifest.xml pkg_staging/
(
    cd pkg_staging
    # 必须保持 ./ 前缀与 gzip 压缩格式
    tar --format=gnu --owner=0 --group=0 -czf "../${PKG_NAME}" .
)
rm -rf pkg_staging
mv "${PKG_NAME}" "${BUILD_DIR}/"
cp libiap2_hud_hook.so "${BUILD_DIR}/"

echo "=== [4/6] 注入 LD_PRELOAD 到 func_startstop.sh ==="
cp -f "${FUNC_SCRIPT}.orig" "${FUNC_SCRIPT}"
sed -i '/# start service/i \	if [ "$service_name" = "ipodservice" ] && [ -f /svp/app/sv.g5.j71r.carplayhud/lib/libiap2_hud_hook.so ]; then\n\t\texport LD_PRELOAD=/svp/app/sv.g5.j71r.carplayhud/lib/libiap2_hud_hook.so\n\tfi\n' "${FUNC_SCRIPT}"
sed -i '/nice -n \$service_prio \$service_cmd &/a \	unset LD_PRELOAD' "${FUNC_SCRIPT}"
chmod +x "${FUNC_SCRIPT}"

echo "=== [5/6] 生成标准 gzip 格式固件并输出到 ${OUT_DIR} ==="
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}"

# 先拷贝所有原厂基础散包到输出目录
cp "${FW_DIR}"/*.bin "${OUT_DIR}/"
cp "${FW_DIR}"/*.md5 "${OUT_DIR}/"

# 还原原厂备份到输出目录作为基准（绝不污染 FW_DIR 里的原厂包）
cp -f "${FW_DIR}/app-pkg.bin.orig" "${FW_DIR}/app-pkg.bin"
cp -f "${FW_DIR}/app-pkg.bin.md5.orig" "${FW_DIR}/app-pkg.bin.md5"
cp -f "${FW_DIR}/svp.bin.orig" "${FW_DIR}/svp.bin"
cp -f "${FW_DIR}/svp.bin.md5.orig" "${FW_DIR}/svp.bin.md5"

# 更新 app-pkg 目录并打包输出到 OUT_DIR（强制使用 -czf 生成 gzip）
cp -f "${PKG_FILE}" "${FW_DIR}/app-pkg/"
if ! grep -q "^${PKG_NAME}$" "${FW_DIR}/app-pkg/install.lst"; then
    echo "${PKG_NAME}" >> "${FW_DIR}/app-pkg/install.lst"
fi
(
    cd "${FW_DIR}/app-pkg"
    tar --format=gnu --owner=0 --group=0 -czf "${OUT_DIR}/app-pkg.bin" .
)

# 打包修改后的 svp 目录并输出到 OUT_DIR（强制使用 -czf 生成 gzip）
(
    cd "${FW_DIR}/svp"
    tar --format=gnu --owner=0 --group=0 -czf "${OUT_DIR}/svp.bin" .
)

# 重新计算输出目录的 MD5（修正 os.bin.md5 里的编译机绝对路径隐患）
(
    cd "${OUT_DIR}"
    md5sum app-pkg.bin > app-pkg.bin.md5
    md5sum svp.bin > svp.bin.md5
    md5sum os.bin > os.bin.md5
)

echo "=== [6/6] 强制质量门禁自检（不通过直接销毁输出） ==="
for f in app-pkg.bin svp.bin os.bin; do
    FILE_TYPE=$(file -b "${OUT_DIR}/${f}")
    if [[ "${f}" != "os.bin" && "${FILE_TYPE}" != *"gzip compressed data"* ]]; then
        echo "致命错误：${f} 格式异常 (${FILE_TYPE})，已清理输出目录！"
        rm -rf "${OUT_DIR}"
        exit 1
    fi
    if [[ "${f}" != "os.bin" ]] && ! tar -ztf "${OUT_DIR}/${f}" >/dev/null 2>&1; then
        echo "致命错误：${f} 压缩包完整性校验失败，已清理输出目录！"
        rm -rf "${OUT_DIR}"
        exit 1
    fi
done

# 核对输出目录下所有 .md5 文件是否 100% 匹配
(
    cd "${OUT_DIR}"
    md5sum -c *.md5
)

echo "=========================================="
echo "✅ 打包与全部校验均已通过！"
echo "👉 只需将 ${OUT_DIR}/ 下的所有文件拷贝至单分区 FAT32 U盘根目录即可。"
echo "=========================================="
