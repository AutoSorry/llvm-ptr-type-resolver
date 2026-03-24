import os
import subprocess
import sys
import time
from pathlib import Path

INPUT_DIR = './ll'
OUT_DIR = './out'
LOG_DIR = './log'

OPT = "/usr/bin/opt-18"
PASS_LIB = "-load-pass-plugin=../build/libPtrTypeResolver.so"
PASS = "-passes=ptr-type-resolver"

def main():
  success_count = 0
  failure_count = 0
  file_count = 0
  total_time = 0.0

  Path(OUT_DIR).mkdir(parents=True, exist_ok=True)
  Path(LOG_DIR).mkdir(parents=True, exist_ok=True)

  if not Path(OPT).exists():
    print(f"Error: {OPT} not found")
    sys.exit(1)

  for root, _, files in os.walk(INPUT_DIR):
    for filename in files:
      if not filename.endswith('.ll'):
        continue
      
      file_count += 1
      input_path = Path(root) / filename
      rel_path = input_path.relative_to(INPUT_DIR)
      
      out_path = Path(OUT_DIR) / rel_path.with_suffix('.txt')
      log_path = Path(LOG_DIR) / rel_path.with_suffix('.txt')
      
      out_path.parent.mkdir(parents=True, exist_ok=True)
      log_path.parent.mkdir(parents=True, exist_ok=True)

      print(f"Processing: {rel_path} ...")

      command = [
        OPT,
        PASS_LIB,
        PASS,
        '-disable-output',
        input_path,
      ]

      try:
        start_time = time.perf_counter()

        result = subprocess.run(
          command,
          capture_output=True,
          text=True,
          check=False
        )

        elapsed_time = time.perf_counter() - start_time
        total_time = total_time + elapsed_time

        out_path.write_text(result.stdout)
        log_path.write_text(result.stderr)

        if result.returncode != 0:
          print(f"  -> Warning: opt returns code ({result.returncode}).")
          failure_count += 1
        else:
          print(f"  Time: {elapsed_time:.3f}s")
          success_count += 1
      
      except FileNotFoundError:
        print(f"\nError: command '{OPT}' not found.")
        sys.exit(1)
      except Exception as e:
        print(f"  -> Unknown error: {e}.")
        failure_count += 1
  
  print("-" * 50)
  if file_count == 0:
    print(f"No .ll fount in '{INPUT_DIR}'.")
  else:
    print("Processed.")
    print(f"File count: {file_count}")
    print(f"  Success: {success_count}")
    print(f"  Failure: {failure_count}")
    print(f"  Total time: {total_time:.3f}s")

if __name__ == '__main__':
  main()