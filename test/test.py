import os
import subprocess
import sys
import time
from pathlib import Path
import json
import csv
from dataclasses import dataclass

INPUT_DIR = './ll'
OUT_DIR = './out'
LOG_DIR = './log'
CSV_DIR = './csv'

OPT = "/usr/bin/opt-18"
PASS_LIB = "-load-pass-plugin=../build/libPtrTypeResolver.so"
PASS = "-passes=ptr-type-resolver"

@dataclass
class Record:
  name: str = ""
  size: int = 0
  line: int = 0
  fn: int = 0
  inst: int = 0
  src: int = 0
  detect: int = 0
  correct: int = 0
  time: float = 0.000

  def parse_result(self, res):
    for line in res.splitlines():
      parts = line.split(':')

      match parts:
        case ["Function", cnt]:
          self.fn = int(cnt.strip())
        case ["Instruction", cnt]:
          self.inst = int(cnt.strip())
        case ["Source", cnt]:
          self.src = int(cnt.strip())
        case ["Detect", cnt]:
          self.detect = int(cnt.strip())
        case ["Correct", cnt]:
          self.correct = int(cnt.strip())
          return
        case _:
          pass
  
  def to_csv_row(self):
    return [
      self.name, 
      f"{round(self.size / 1024, 3)}kB",
      self.line,
      self.fn,
      self.inst,
      self.src,
      self.detect,
      self.correct,
      f"{self.time}s"
    ]
      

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
    csv_data = [["File", "Size", "Line", "Fn", "Inst", "Ptr", "Detect", "Correct", "Time"]]
    
    for filename in files:
      if not filename.endswith('.ll'):
        continue
      
      record = Record()
      record.name = filename

      file_count += 1
      input_path = Path(root) / filename
      rel_path = input_path.relative_to(INPUT_DIR)

      record.size = os.path.getsize(input_path)
      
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
        record.time = round(elapsed_time, 3)
        total_time = total_time + elapsed_time

        out_path.write_text(result.stdout)
        log_path.write_text(result.stderr)

        if result.returncode != 0:
          print(f"  -> Warning: opt returns code ({result.returncode}).")
          failure_count += 1
        else:
          print(f"  Time: {elapsed_time:.3f}s")
          success_count += 1
          record.parse_result(result.stdout)
      
      except FileNotFoundError:
        print(f"\nError: command '{OPT}' not found.")
        sys.exit(1)
      except Exception as e:
        print(f"  -> Unknown error: {e}.")
        failure_count += 1

      try:
        result = subprocess.run(
          ['cloc', '--json', input_path],
          capture_output=True,
          text=True,
          check=True
        )

        data = json.loads(result.stdout)
        record.line = data["SUM"]["code"]
      
      except Exception as e:
        print(f"  -> Unknown error: {e}.")
      
      csv_data.append(record.to_csv_row())
  
    csv_path = f'./csv/{os.path.basename(root)}.csv'
    with open(csv_path, 'w', newline='', encoding='utf-8') as file:
      writer = csv.writer(file)
      writer.writerows(csv_data)

  print("-" * 50)
  if file_count == 0:
    print(f"No .ll found in '{INPUT_DIR}'.")
  else:
    print("Processed.")
    print(f"File count: {file_count}")
    print(f"  Success: {success_count}")
    print(f"  Failure: {failure_count}")
    print(f"  Total time: {total_time:.3f}s")

if __name__ == '__main__':
  main()