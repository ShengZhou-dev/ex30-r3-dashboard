"""Offline validation only. No serial port access or flash writes."""
import argparse
from hashlib import sha256
from pathlib import Path
import struct
import sys

TABLE_SHA256 = "3f901b507638ee83ca50c3123189934c526357cd1b5475aed4e73935bc37058e"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def check_app(data):
    require(0x100 <= len(data) <= 0x7f0000 and data[0] == 0xe9 and
            data[12:14] == b'\x12\x00' and data[23] == 1, "Expected ESP32-P4 app with SHA256")
    require(data[0x50:0x70].split(b'\0')[0] == b'ex30_gx784' and
            data[0x30:0x50].split(b'\0')[0] == b'0.5.9', "Wrong project or firmware version")
    end = 24
    for _ in range(data[1]):
        require(end+8 <= len(data), "Truncated segment header")
        end += 8+struct.unpack_from("<I", data, end+4)[0]
    end = (end//16+1)*16
    require(end+32 == len(data) and sha256(data[:end]).digest() == data[end:],
            "Invalid image size or digest")
    print("P4 EX30 GX R3 v0.5.9 image OK. SHA256", sha256(data).hexdigest())


def check_build(build):
    cfg = (build/'config/sdkconfig.h').read_text().splitlines()
    for define in ('ESPTOOLPY_FLASHSIZE_16MB 1', 'PARTITION_TABLE_OFFSET 0x8000',
                   'BT_NIMBLE_MAX_CONNECTIONS 2', 'BT_NIMBLE_ROLE_CENTRAL 1', 'BT_NIMBLE_ROLE_PERIPHERAL 1',
                   'ESP_HOSTED_IDF_SLAVE_TARGET "esp32c5"', 'ESP_HOSTED_SDIO_1_BIT_BUS 1',
                   'ESP_HOSTED_SDIO_PIN_D0 14', 'ESP_HOSTED_SDIO_PIN_D1 15', 'ESP_HOSTED_SDIO_PIN_CLK 18',
                   'ESP_HOSTED_SDIO_PIN_CMD 19', 'ESP_HOSTED_SDIO_GPIO_RESET_SLAVE 54'):
        require('#define CONFIG_'+define in cfg, 'Check '+define)
    table = (build/'partition_table/partition-table.bin').read_bytes()
    require(sha256(table).hexdigest() == TABLE_SHA256, "Unexpected partition table in build")
    require('0x10000 ex30_gx784.bin' in (build/'app-flash_args').read_text().splitlines(),
            "Incorrect app offset")
    print("R3 build configuration, partition table, application offset and C5 SDIO OK")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--build', type=Path, help="ESP-IDF build directory")
    source.add_argument('--app', type=Path, help="Pre-built P4 app image")
    parser.add_argument('--backup', type=Path, help="16 MiB unencrypted P4 dump to compare partition layout")
    args = parser.parse_args()
    if args.build:
        check_build(args.build)
    check_app((args.app or args.build/'ex30_gx784.bin').read_bytes())
    if args.backup:
        require(args.backup.stat().st_size == 16*1024*1024, "Backup is not 16 MiB")
        with args.backup.open('rb') as f:
            f.seek(0x8000)
            require(sha256(f.read(0xc00)).hexdigest() == TABLE_SHA256,
                    "Partition table differs from reference R3. Stop here.")
        print("Backup partition layout matches. Confirm board revision, panel and bootloader separately.")
    else:
        print("No backup supplied. Device compatibility has NOT been checked.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit("STOP: "+str(exc))
