#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <ostream>

// ============================================================
// 管道帧协议 — 跨进程前后端通信
// 帧格式: [4B length (LE)][2B type][2B flags][payload]
// 后端通过 std::cout 写入, 前端通过 QProcess 读取 stdout
// ============================================================

// 消息类型
enum FrameType : uint16_t {
    MSG_INIT    = 0x0001,   // 开始评测: cnt(int), prob_cnt(int)
    MSG_CASE    = 0x0002,   // 测试点完成: ci, pi, ti, verdict, cpuMs, ojMs, memMB, score
    MSG_PROBLEM = 0x0003,   // 选手-题目完成: ci, pi
    MSG_TICK    = 0x0004,   // 进度 tick: completed(int), total(int)
    MSG_FINAL   = 0x0005,   // 全部完成: ok(int), compile_out_len, compile_out, contestants_bin_len, contestants_bin
    MSG_ERROR   = 0x0006,   // 错误: error_msg_len, error_msg
};

// 帧头部（固定 8 字节）
struct FrameHeader {
    uint32_t length;   // payload 长度（不含头部），小端序
    uint16_t type;     // 消息类型
    uint16_t flags;    // 预留标志位，当前恒为 0
};
static_assert(sizeof(FrameHeader) == 8, "FrameHeader must be exactly 8 bytes");

// ---- 写入端（后端使用） ----

// 写入任意 payload
inline void writeFrame(std::ostream& os, FrameType type, const void* payload, uint32_t length)
{
    FrameHeader hdr{};
    hdr.length = length;
    hdr.type   = static_cast<uint16_t>(type);
    hdr.flags  = 0;
    os.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    if (payload && length > 0)
        os.write(reinterpret_cast<const char*>(payload), length);
    os.flush();
}

// 写入字符串（自动计算长度）
inline void writeFrameStr(std::ostream& os, FrameType type, const char* str)
{
    uint32_t len = str ? static_cast<uint32_t>(std::strlen(str)) : 0;
    writeFrame(os, type, str, len);
}

// ---- 读取端（前端使用） ----

class FrameParser {
  public:
    // 追加新读取的字节到内部缓冲区
    void feed(const char* data, size_t len)
    {
        if (data && len > 0)
            m_buf.insert(m_buf.end(), data, data + len);
    }

    // 尝试提取一条完整帧
    // 返回 true 表示成功提取，hdr 和 payload 被填充
    bool tryExtract(FrameHeader& hdr, std::string& payload)
    {
        if (m_buf.size() < sizeof(FrameHeader))
            return false;

        // 小端序读取头部
        std::memcpy(&hdr.length, m_buf.data() + 0, 4);
        std::memcpy(&hdr.type,   m_buf.data() + 4, 2);
        std::memcpy(&hdr.flags,  m_buf.data() + 6, 2);

        uint32_t total = 8u + hdr.length;
        if (m_buf.size() < total)
            return false;

        // 切出 payload
        payload.assign(m_buf.data() + 8, hdr.length);

        // 删除已消费的字节
        m_buf.erase(m_buf.begin(), m_buf.begin() + static_cast<ptrdiff_t>(total));
        return true;
    }

    // 缓冲区中尚未消费的数据量
    size_t pendingBytes() const { return m_buf.size(); }

  private:
    std::vector<char> m_buf;
};
