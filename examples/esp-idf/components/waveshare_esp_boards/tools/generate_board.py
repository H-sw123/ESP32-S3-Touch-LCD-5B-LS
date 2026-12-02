#!/usr/bin/env python3
"""Generate BMGR C into the build tree and framework-neutral constants from YAML."""
import argparse
import pathlib
import subprocess
import sys
import yaml

COMPONENT = pathlib.Path(__file__).resolve().parents[1]
ROOT = COMPONENT.parents[3]
BOARD = COMPONENT / 'boards/esp32_s3_touch_lcd_5_ls'

def header():
    p = {x['name']: x['config'] for x in yaml.safe_load((BOARD / 'board_peripherals.yaml').read_text())['peripherals']}
    d = {x['name']: x for x in yaml.safe_load((BOARD / 'board_devices.yaml').read_text())['devices']}
    rgb = d['display_lcd']['config']['rgb_panel_config']
    t = rgb['timings']
    values = {'WIDTH': t['h_res'], 'HEIGHT': t['v_res'], 'PCLK_HZ': t['pclk_hz'],
              'I2C_SDA': p['i2c_control']['pins']['sda'], 'I2C_SCL': p['i2c_control']['pins']['scl'],
              'SPI_MOSI': p['spi_storage_eth']['spi_bus_config']['mosi_io_num'],
              'SPI_MISO': p['spi_storage_eth']['spi_bus_config']['miso_io_num'],
              'SPI_SCLK': p['spi_storage_eth']['spi_bus_config']['sclk_io_num'],
              'UART_TX': p['uart_rs485']['tx_io_num'], 'UART_RX': p['uart_rs485']['rx_io_num'],
              'UART_BAUD': p['uart_rs485']['uart_config']['baud_rate'],
              'TOUCH_ADDRESS': d['lcd_touch']['peripherals'][0]['i2c_addr'][0] >> 1,
              'FRAMEBUFFERS': rgb['num_fbs']}
    for key in ['hsync', 'vsync', 'de', 'pclk']:
        values[key.upper()] = rgb[key + '_gpio_num']
    for key in ['hsync_pulse_width', 'hsync_back_porch', 'hsync_front_porch', 'vsync_pulse_width', 'vsync_back_porch', 'vsync_front_porch']:
        values[key.upper()] = t[key]
    for i, pin in enumerate(rgb['data_gpio_nums']):
        values[f'DATA{i}'] = pin
    return '#pragma once\n/* Generated from Board Manager YAML by examples/esp-idf/components/waveshare_esp_boards/tools/generate_board.py. */\n' + ''.join(f'#define WS_{k} {v}\n' for k, v in values.items())

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--manager', type=pathlib.Path)
    parser.add_argument('--output', type=pathlib.Path)
    args = parser.parse_args()
    target = COMPONENT / 'include/waveshare_hw.h'
    if args.check:
        if not target.exists() or target.read_text() != header():
            raise SystemExit('Hardware header is stale; run examples/esp-idf/components/waveshare_esp_boards/tools/generate_board.py')
    elif args.manager:
        if not args.output:
            parser.error('--output is required with --manager')
        args.output.mkdir(parents=True, exist_ok=True)
        (args.output / 'main').mkdir(exist_ok=True)
        (args.output / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\n')
        subprocess.run([sys.executable, str(args.manager / 'gen_bmgr_config_codes.py'),
                        '-b', 'esp32_s3_touch_lcd_5_ls', '-c', str(BOARD),
                        '--project-dir', str(args.output), '--log-level', 'ERROR'], check=True)
    else:
        target.write_text(header())

if __name__ == '__main__':
    main()
