import argparse
import os
import subprocess
import sys
import time
import threading
from pathlib import Path
import json
import csv
from dataclasses import dataclass

INPUT_DIR = './ll'
OUT_DIR = './out'
LOG_DIR = './log'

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
      self.correct,
      f"{self.time}s"
    ]
      

def main():
  parser = argparse.ArgumentParser(description="Process LLVM bitcode files for a specific project.")
  parser.add_argument("project", help="The name of the project (folder name in ./ll)")
  args = parser.parse_args()

  project_name = args.project
  input_base_dir = Path('./ll') / project_name
  out_base_dir = Path('./out') / project_name
  log_base_dir = Path('./log') / project_name

  success_count = 0
  failure_count = 0
  file_count = 0
  total_time = 0.0

  out_base_dir.mkdir(parents=True, exist_ok=True)
  log_base_dir.mkdir(parents=True, exist_ok=True)

  if not Path(OPT).exists():
    print(f"Error: {OPT} not found")
    sys.exit(1)

  for root, _, files in os.walk(input_base_dir):
    csv_data = [["File", "Size", "Line", "Fn", "Inst", "Ptr", "Correct", "Time"]]
    
    for filename in files:
      if not filename.endswith('.ll'):
        continue
      
      record = Record()
      record.name = filename

      file_count += 1
      input_path = Path(root) / filename
      rel_path = input_path.relative_to(input_base_dir)

      record.size = os.path.getsize(input_path)
      
      out_path = out_base_dir / rel_path.with_suffix('.txt')
      log_path = log_base_dir / rel_path.with_suffix('.txt')
      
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

      def stream_stderr(proc, log_path):
        """Continuously read stderr and write to log file (flush every line)."""
        with open(log_path, 'w', encoding='utf-8') as f:
          try:
            for line in iter(proc.stderr.readline, ''):
              f.write(line)
              f.flush()
          except ValueError:
            pass  # stderr closed by communicate() — safe to ignore
          f.flush()

      try:
        start_time = time.perf_counter()

        TIMEOUT_SECONDS = 10000

        # Open output file FIRST and pass fd directly to subprocess.
        # This streams stdout straight to disk instead of buffering in memory.
        with open(out_path, 'w', encoding='utf-8') as out_file:

          proc = subprocess.Popen(
            command,
            stdout=out_file,
            stderr=subprocess.PIPE,
            text=True,
          )

          # Thread exclusively reads stderr; main thread waits for process
          stderr_thread = threading.Thread(target=stream_stderr, args=(proc, log_path))
          stderr_thread.daemon = True
          stderr_thread.start()

          try:
            proc.wait(timeout=TIMEOUT_SECONDS)
          except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            elapsed_time = time.perf_counter() - start_time
            record.time = round(elapsed_time, 3)
            total_time = total_time + elapsed_time
            stderr_thread.join(timeout=5)
            print(f"  -> Timeout after {TIMEOUT_SECONDS}s (process killed).")
            failure_count += 1
            continue

        # out_file closed; wait for stderr thread to finish
        stderr_thread.join()

        elapsed_time = time.perf_counter() - start_time
        record.time = round(elapsed_time, 3)
        total_time = total_time + elapsed_time

        if proc.returncode != 0:
          print(f"  -> Warning: opt returns code ({proc.returncode}).")
          failure_count += 1
        else:
          # Parsing only needs the first few lines (stats are at the top).
          # Read a small header to avoid loading the entire output file.
          with open(out_path, 'r', encoding='utf-8') as f:
            stats_header = f.read(4096)  # 4KB is plenty for stats
          print(f"  Time: {elapsed_time:.3f}s")
          success_count += 1
          record.parse_result(stats_header)
      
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
    print(f"No .ll found in '{input_base_dir}'.")
  else:
    print("Processed.")
    print(f"File count: {file_count}")
    print(f"  Success: {success_count}")
    print(f"  Failure: {failure_count}")
    print(f"  Total time: {total_time:.3f}s")

if __name__ == '__main__':
  main()