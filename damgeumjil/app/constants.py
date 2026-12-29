# Index i means the attempt from +i to +(i+1): (success, keep, destroy) in percent.
BASE_ODDS = [
    (100, 0, 0), (90, 10, 0), (80, 20, 0), (70, 28, 2), (60, 35, 5),
    (50, 40, 10), (45, 45, 10), (40, 50, 10), (35, 55, 10), (30, 60, 10),
    (25, 65, 10), (22, 68, 10), (20, 70, 10), (18, 72, 10), (15, 75, 10),
    (12, 78, 10), (10, 80, 10), (8, 82, 10), (6, 84, 10), (4, 85, 11),
]
SUCCESS_MULT = 2.0          # permanent
FEVER_MULT = 1.5            # TUNABLE, multiplies on top of SUCCESS_MULT

ENHANCE_COST = [
    10, 20, 50, 100, 200, 500, 1_000, 2_000, 5_000, 10_000,
    20_000, 30_000, 40_000, 50_000, 70_000,
    100_000, 150_000, 200_000, 300_000, 500_000,
]

SELL_NORMAL = {
    1: 10, 2: 30, 3: 90, 4: 230, 5: 600, 6: 1_900, 7: 4_500,
    8: 10_500, 9: 29_000, 10: 75_000, 11: 180_000, 12: 410_000,
    13: 900_000, 14: 1_500_000,
    # TUNABLE from here
    15: 3_000_000, 16: 6_300_000, 17: 14_000_000, 18: 34_000_000,
    19: 96_000_000, 20: 370_000_000, 21: 500_000_000,
}
# Hidden swords use this price if listed, otherwise SELL_NORMAL * HIDDEN_SELL_MULT.
SELL_HIDDEN = {
    9: 125_000, 12: 1_250_000, 13: 2_100_000, 14: 3_400_000, 20: 400_000_000,
}
HIDDEN_SELL_MULT = 2.5      # TUNABLE
SELL_JITTER = 0.10          # TUNABLE, uniform +-10%
HIDDEN_RATE = 0.12          # chance that a newly issued sword is a hidden type

# Reward for beating a sword of this level.
BATTLE_REWARD = {
    # TUNABLE: 1-9 and 21
    1: 3, 2: 10, 3: 30, 4: 80, 5: 200, 6: 600, 7: 1_400, 8: 3_500, 9: 9_000,
    10: 20_000, 11: 80_000, 12: 110_000, 13: 300_000, 14: 550_000,
    15: 1_000_000, 16: 2_500_000, 17: 5_100_000, 18: 12_100_000,
    19: 35_000_000, 20: 110_000_000,
    21: 150_000_000,
}
REWARD_JITTER = 0.10        # TUNABLE
BATTLES_PER_DAY = 10

# Index = current level 0..14. Always succeeds, lands on a random higher level up to +15.
ADVANCED_COST = [10, 15, 20, 25, 30, 35, 50, 100, 200, 300,
                 400, 600, 800, 1_000, 1_500]
ADVANCED_MAX_LEVEL = 15
ADVANCED_WEIGHT_RATIO = 0.6  # TUNABLE, each higher level is 0.6x as likely

ATTENDANCE_GOLD = 10_000_000
DAILY_GIFT_SHARDS = 10_000
START_GOLD = 50_000          # TUNABLE

BREAK_SHARD_CHANCE = 0.50    # TUNABLE
BREAK_SHARD_PER_LEVEL = 2    # TUNABLE, amount = destroyed level * 2
BREAK_SHARD_DAILY_CAP = 100

FEVER_MIN_BREAK_LEVEL = 10
FEVER_CHANCE = 0.20          # TUNABLE
FEVER_SECONDS = 600          # TUNABLE

SYNTH_GOLD = 1_000_000
SYNTH_SHARDS = 100
SYNTH_MIN_MATERIAL = 10
SYNTH_RATE = {               # TUNABLE, material level: success percent
    10: 2, 11: 3, 12: 4, 13: 5, 14: 6, 15: 8, 16: 12,
    17: 18, 18: 27, 19: 40, 20: 60, 21: 80,
}
MAX_SWORDS = 2               # one equipped, one stored
