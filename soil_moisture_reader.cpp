/*
 * Soil Moisture Sensor Reader
 * ----------------------------
 * Reads analog moisture values sent by an Arduino over USB serial
 * and prints them to the terminal with timestamps.
 *
 * Build:  g++ -o soil_moisture_reader soil_moisture_reader.cpp
 * Run:    ./soil_moisture_reader
 */

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

// ── Configuration ───────────────────────────────────────────────
static const char *SERIAL_PORT = "/dev/ttyACM0"; // Change if needed
static const speed_t BAUD_RATE = B9600;
// ────────────────────────────────────────────────────────────────

// Flag for clean Ctrl+C shutdown
static volatile sig_atomic_t running = 1;

void handle_sigint(int /*sig*/) { running = 0; }

// Open and configure the serial port. Returns fd on success, -1 on failure.
int open_serial(const char *port, speed_t baud) {
  int fd = open(port, O_RDONLY | O_NOCTTY);
  if (fd < 0) {
    std::fprintf(stderr, "[ERROR] Cannot open %s: %s\n", port,
                 std::strerror(errno));
    return -1;
  }

  // Get current terminal settings
  struct termios tty {};
  if (tcgetattr(fd, &tty) != 0) {
    std::fprintf(stderr, "[ERROR] tcgetattr failed: %s\n",
                 std::strerror(errno));
    close(fd);
    return -1;
  }

  // Set baud rate
  cfsetispeed(&tty, baud);
  cfsetospeed(&tty, baud);

  // Configure for raw serial input:
  //   8 data bits, no parity, 1 stop bit, no flow control
  tty.c_cflag = (tty.c_cflag & ~CSIZE) | CS8; // 8-bit characters
  tty.c_cflag |= CLOCAL | CREAD;              // Enable receiver, ignore modem
  tty.c_cflag &= ~(PARENB | PARODD);          // No parity
  tty.c_cflag &= ~CSTOPB;                     // 1 stop bit
  tty.c_cflag &= ~CRTSCTS;                    // No hardware flow control

  // Raw input — no echo, no canonical processing, no signals
  tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);

  // No software flow control
  tty.c_iflag &= ~(IXON | IXOFF | IXANY);
  tty.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);

  // Raw output
  tty.c_oflag &= ~OPOST;

  // Read behaviour: return after 1 byte, with a 1-second timeout
  tty.c_cc[VMIN] = 0;
  tty.c_cc[VTIME] = 10; // 10 × 0.1s = 1 second

  if (tcsetattr(fd, TCSANOW, &tty) != 0) {
    std::fprintf(stderr, "[ERROR] tcsetattr failed: %s\n",
                 std::strerror(errno));
    close(fd);
    return -1;
  }

  // Flush any stale data sitting in the buffer
  tcflush(fd, TCIFLUSH);

  return fd;
}

// Get the current local time as a formatted string.
void get_timestamp(char *buf, std::size_t len) {
  std::time_t now = std::time(nullptr);
  std::strftime(buf, len, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
}

// Try to parse a line as a plain integer. Returns true on success.
bool parse_reading(const char *line, int &value) {
  char *end = nullptr;
  long v = std::strtol(line, &end, 10);

  // Reject empty strings and lines with trailing non-whitespace
  if (end == line)
    return false;
  while (*end != '\0') {
    if (*end != ' ' && *end != '\t' && *end != '\r' && *end != '\n')
      return false;
    ++end;
  }
  value = static_cast<int>(v);
  return true;
}

int main() {
  // Register Ctrl+C handler for clean exit
  std::signal(SIGINT, handle_sigint);

  std::printf("Soil Moisture Reader — press Ctrl+C to quit\n\n");

  int fd = open_serial(SERIAL_PORT, BAUD_RATE);
  if (fd < 0)
    return 1;

  std::printf("[INFO] Connected to %s\n\n", SERIAL_PORT);

  // Read serial data one byte at a time, assembling lines
  char line_buf[256];
  int line_pos = 0;

  while (running) {
    char ch;
    ssize_t n = read(fd, &ch, 1);

    if (n < 0) {
      std::fprintf(stderr, "[ERROR] Read failed: %s\n", std::strerror(errno));
      break;
    }

    if (n == 0)
      continue; // Timeout, no data — just loop

    // Build up a line until we hit newline
    if (ch == '\n' || ch == '\r') {
      if (line_pos == 0)
        continue; // Skip empty lines

      line_buf[line_pos] = '\0';
      line_pos = 0;

      // Parse and display the reading
      int value;
      if (parse_reading(line_buf, value)) {
        char ts[32];
        get_timestamp(ts, sizeof(ts));
        std::printf("[%s]  Moisture: %d\n", ts, value);
        std::fflush(stdout);
      }
      // Malformed lines are silently skipped
    } else {
      if (line_pos < (int)sizeof(line_buf) - 1) {
        line_buf[line_pos++] = ch;
      }
    }
  }

  close(fd);
  std::printf("\n[INFO] Stopped by user.\n");
  return 0;
}
