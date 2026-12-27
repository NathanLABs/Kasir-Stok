#pragma once

#include <QString>
#include <QStringList>

namespace ks {

enum class ErrorCode {
    DatabaseCorrupt,
    DatabaseTooNew,
    DatabaseUnavailable,
    NotKasirStok,
    SaveFailed,
    InvalidPin,
    WrongPin,
    PinLocked,
    WrongRecoveryCode,
    OwnerExists,
    UserInactive,
    NeedsOwner,
    NameRequired,
    NameTaken,
    PriceRequired,
    PriceTooHigh,
    BarcodeTaken,
    KindLocked,
    CategoryInUse,
    LastCategory,
    InvalidQty,
    CostRequired,
    CostTooHigh,
    NothingToChange,
    NoteRequired,
    EmptyCart,
    OutOfStock,
    ItemArchived,
    TenderedTooLow,
    DiscountTooLarge,
    PriceChanged,
    ClockBehind,
    AlreadyVoided,
    InvalidRefund,
    AmountRequired,
    AmountTooHigh,
    ShiftNotOpen,
    ShiftAlreadyOpen,
    ShiftChanged,
    CustomerRequired,
    NothingOwed,
    InstallmentTooHigh,
    HasReturns,
    NothingToReturn,
    ReturnTooMuch,
    BackupFailed,
    BackupCorrupt,
    BackupBusy,
    BackupEmpty,
    BackupTargetMissing,
    RestoreFailed,
    PrinterNotSet,
    PrinterMissing,
    PrintFailed,
    InvalidImage,
    FileBusy,
    FileNotSaved,
    ImportUnreadable,
    ImportOldExcel,
    ImportColumns,
    ImportTitleTwice,
    ImportEmpty,
    ImportTooLarge,
    ImportRowFailed,
    GoogleOffline,
    GoogleCancelled,
    GoogleTooSlow,
    GoogleNotAllowed,
    GoogleExpired,
    GoogleBusy,
    GoogleRefused,
    GoogleGone,
    Count
};

struct Error
{
    ErrorCode code;
    QStringList args = {};
    QString detail = {};
};

QString errorText(const Error &error);

} // namespace ks
