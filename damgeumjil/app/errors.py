"""Game errors with Korean messages that say what is missing and what to do next."""
from .rules import won

STATUS = {
    "AUTH_REQUIRED": 401, "LOGIN_FAILED": 401, "BAD_INVITE": 403, "ADMIN_ONLY": 403,
    "BAD_ORIGIN": 403, "BAD_ADMIN_CODE": 403, "REQUEST_CONFLICT": 409, "NAME_TAKEN": 409,
    "TOO_MANY_ATTEMPTS": 429, "TOO_FAST": 429, "NOT_FOUND": 404, "METHOD_NOT_ALLOWED": 405,
    "SERVER_ERROR": 500, "BUSY": 503,
}

MESSAGES = {
    "MAX_LEVEL": "이미 최고 단계예요. +20 검은 합성으로만 더 올릴 수 있어요.",
    "NOT_ENOUGH_GOLD": lambda d: f"골드가 {won(d['required'] - d['owned'])} 모자라요. 검을 팔거나 출석 골드를 받아 보세요.",
    "NOT_ENOUGH_SHARDS": lambda d: f"별조각이 {won(d['required'] - d['owned'])}개 모자라요. 매일 선물을 받으면 채워져요.",
    "CANNOT_SELL_ZERO": "+0 검은 팔 수 없어요. 한 번이라도 강화한 뒤에 팔아 주세요.",
    "ADVANCED_LEVEL_TOO_HIGH": "상급강화는 +14 검까지만 돼요. 이 검은 일반 강화로 올려 주세요.",
    "FUSION_NEEDS_20": "합성은 장착한 검이 +20일 때만 할 수 있어요.",
    "FUSION_NEEDS_MATERIAL": "재료가 없어요. 보관함에 +10 이상 검을 넣어 주세요.",
    "BATTLE_LIMIT": "오늘 배틀을 다 썼어요. 자정이 지나면 다시 채워져요.",
    "MY_SWORD_ZERO": "+0 검으로는 싸울 수 없어요. 먼저 한 번 강화해 주세요.",
    "BAD_OPPONENT": "그 상대와는 싸울 수 없어요. 친구 목록에서 다시 골라 주세요.",
    "OPPONENT_ZERO": "상대가 지금 +0 검을 들고 있어요. 조금 뒤에 다시 도전해 주세요.",
    "NO_OPPONENT": "지금 싸울 수 있는 친구가 없어요. 친구가 검을 강화하면 다시 찾아 주세요.",
    "ALREADY_CLAIMED": "오늘은 이미 받았어요. 자정이 지나면 다시 받을 수 있어요.",
    "AUTH_REQUIRED": "로그인이 필요해요. 이름과 PIN으로 들어와 주세요.",
    "LOGIN_FAILED": "이름이나 PIN이 맞지 않아요. 잊었다면 관리자 친구에게 초기화를 부탁하세요.",
    "BAD_INVITE": "초대 코드가 맞지 않아요. 초대한 친구에게 다시 물어봐 주세요.",
    "BAD_NAME": "이름은 한글, 영문, 숫자로 2~10자까지 쓸 수 있어요.",
    "BAD_PIN": "PIN은 숫자 6자리로 정해 주세요.",
    "NAME_TAKEN": "이미 있는 이름이에요. 내 이름이면 로그인하고, 아니면 다른 이름을 골라 주세요.",
    "ROOM_FULL": lambda d: f"방이 꽉 찼어요. 최대 {d['max']}명까지 들어올 수 있어요.",
    "TOO_MANY_ATTEMPTS": "여러 번 틀려서 잠시 잠겼어요. 15분 뒤에 다시 해 주세요.",
    "BAD_MESSAGE": lambda d: f"메시지는 1자부터 {d['max']}자까지 보낼 수 있어요.",
    "TOO_FAST": "메시지를 너무 빨리 보내고 있어요. 몇 초 뒤에 다시 보내 주세요.",
    "ADMIN_ONLY": "관리자만 할 수 있어요. 설정에서 관리자 코드를 먼저 넣어 주세요.",
    "BAD_ADMIN_CODE": "관리자 코드가 맞지 않아요. 서버를 만든 친구에게 확인해 주세요.",
    "FEVER_ACTIVE": "이미 피버가 켜져 있어요. 끝난 뒤에 다시 켜 주세요.",
    "BAD_SEASON": lambda d: f"확인 숫자가 달라요. 지금 시즌 번호 {d['season']}을 그대로 입력해 주세요.",
    "REQUEST_CONFLICT": "같은 요청 번호로 다른 요청이 왔어요. 새로고침한 뒤 다시 해 주세요.",
    "BAD_REQUEST_ID": "요청 번호가 없어요. 새로고침한 뒤 다시 해 주세요.",
    "BAD_REQUEST": "요청을 이해하지 못했어요. 새로고침한 뒤 다시 해 주세요.",
    "BAD_ORIGIN": "다른 사이트에서 온 요청이라 막았어요. 게임 주소로 직접 들어와 주세요.",
    "NOT_FOUND": "찾는 것이 없어요. 처음 화면으로 돌아가 주세요.",
    "METHOD_NOT_ALLOWED": "이 주소는 그렇게 쓸 수 없어요. 새로고침해 주세요.",
    "BUSY": "서버가 붐벼요. 잠시 뒤에 자동으로 다시 시도할게요.",
    "SERVER_ERROR": "서버에서 문제가 생겼어요. 잠시 뒤에 다시 해 주세요.",
}


class GameError(Exception):
    def __init__(self, code, **details):
        super().__init__(code)
        self.code = code
        self.details = details
        self.status = STATUS.get(code, 400)

    @property
    def message(self):
        m = MESSAGES[self.code]
        return m(self.details) if callable(m) else m

    def body(self):
        return {"ok": False, "error": {"code": self.code, "message": self.message,
                                       "details": self.details}}
