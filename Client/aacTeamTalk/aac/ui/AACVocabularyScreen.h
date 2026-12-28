#pragma once
#include "AACScreenBase.h"

class AACVocabularyScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACVocabularyScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { emit backRequested(); return true; }

signals:
    void backRequested();
    void vocabularyChosen(const QString& vocabId);
};
