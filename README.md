# Tic-Tac-Toe 30×30 (5 quân thẳng hàng) — AI Agent & Web Demo

Dự án Bài 1 cho trò chơi **Tic-Tac-Toe 5 quân thẳng hàng trên bàn 30×30**, cài đặt các chiến lược theo yêu cầu đề bài:
- **Minimax** và **Minimax + Alpha-Beta** với hàm lượng giá heuristic.
- **MCTS-UCT**: $\text{UCT}(i) = \frac{W_i}{N_i} + c \cdot \sqrt{\frac{\ln N_p}{N_i}}$ với hai chế độ **Rollout ngẫu nhiên** và **Rollout heuristic**.

## 1. Biên dịch
```bash
cd tic-tac-toe-agent
make build
```

## 2. Chạy Web Demo (Người vs Máy & AI vs AI)
```bash
make serve
# Mở trình duyệt tại http://127.0.0.1:8081
```

Tính năng trên giao diện:
- **Người (X) vs Máy (O)**, **Máy (X) vs Người (O)**, **Máy vs Máy (Auto-play)**, **Người vs Người**.
- Chuyển đổi trực tiếp giữa **Minimax + Alpha-Beta**, **Minimax thuần**, **MCTS-UCT + Heuristic Rollout**, **MCTS-UCT + Random Rollout**, và **Random** (đối thủ cơ sở).
- Chỉnh `Depth`, `Iterations`, hằng số khám phá `c`.
- **AI Inspector** hiển thị thanh Evaluation Bar, số nút duyệt, thời gian (ms), và bảng $N_i, W_i/N_i, \text{UCT}$ tại nút gốc.

## 3. Chạy Thực nghiệm cho Báo cáo

### So sánh số nút duyệt Minimax vs Alpha-Beta
```bash
mkdir -p results
./bin/tic_tac_toe_agent --exp pruning --out results/pruning.csv
```

### Đấu đối kháng (≥50 ván, tự đổi lượt đi trước)
```bash
./bin/tic_tac_toe_agent --exp matchup \
  --p1 mcts_heuristic:1000:1.4 \
  --p2 mcts_random:1000:1.4 \
  --games 50 --threads 8
```

### Khảo sát $c \in \{0.5, 1.0, 1.4, 2.0\}$ theo `iterations`
```bash
./bin/tic_tac_toe_agent --exp uct-sweep \
  --rollout heuristic --opp random \
  --games 50 --threads 8 --out results/uct_sweep.csv
```

### Chế độ CLI chuẩn
```bash
./bin/tic_tac_toe_agent -f   # Agent đi trước, đọc/ghi tọa độ "row col" qua stdin/stdout
```
